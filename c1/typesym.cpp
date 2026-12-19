// typesym.obj: Declarator_t::TypeSymbol, the step that gives a declared symbol its final type and storage class once
// the GrammarTypeBuilder has finished, with its two helpers (function type check, array decay). Status: src/c1/typesym.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

class Symbol_t;
class Type_t;
class GrammarTypeBuilder;
struct Id_t { unsigned int m_unk0; char* m_name; unsigned int m_flags; };   // +0x08 bit 29: a C runtime entry name
enum WarningNumber { };
enum ErrorNumber2 { };

class Type_t {
public:
    unsigned short m_code;                           // +0x00
    unsigned short m_quals;                          // +0x02
    union { Type_t const* m_base; struct ClassInfo* m_info; };   // +0x04
    union { long m_val; Type_t const* m_sub; };      // +0x08
    unsigned char m_pad[8];
    unsigned long getSizeofBasicType() const;                                               // 0x10a43430
    Type_t const* SubstituteCallingConvention(unsigned short cc) const;                     // 0x10a43f90
    Type_t const* AddProperty(unsigned short a) const;                                      // 0x10a43fe0
};
struct ClassInfo { unsigned char m_x0; unsigned char m_flags; };   // +0x01 bit 0: complete

class Symbol_t {
public:
    unsigned char m_pad[0x18];
    Type_t const* m_type;                            // +0x18
    unsigned short get_align() const;                                                       // 0x10a251c0
};

struct s_StunArray { Symbol_t* m_sym; unsigned char m_pad[0x14]; };   // 0x18 bytes
extern s_StunArray Stun_array[];                                                           // 0x10aa4938
extern int StunDepth;                                                                      // 0x10a8bd98
extern unsigned char BlockScope;                                                           // 0x10aa54e2

struct PchC_s { unsigned char m_raw[0x9c8]; };
extern PchC_s PchC;                                                                        // 0x10a8b2e8
#define PC_fGz    (((unsigned char*)&PchC)[0x25])                                          // 0x10a8b30d /Gz
#define PC_fGr    (((unsigned char*)&PchC)[0x26])                                          // 0x10a8b30e /Gr
#define PC_fWarnClr (((unsigned char*)&PchC)[0x3f])                                        // 0x10a8b327
extern unsigned int PchS_flags_af8c;                                                       // 0x10a8af8c (PchS+0x9c)

extern Id_t* g_idEntry0;                                                                   // 0x10a8ae6c
extern Id_t* g_idEntry1;                                                                   // 0x10a8ae70
extern Id_t* g_idEntry2;                                                                   // 0x10a8ae74
extern Id_t* g_idEntry3;                                                                   // 0x10a8ae78
extern Id_t* g_idEntry4;                                                                   // 0x10a8ae7c
extern Type_t const* DefaultIntType;                                                       // 0x10a8a584

class GrammarTypeBuilder {                           // 0x48 bytes
public:
    void FinishType();                                                                      // 0x10a45220
    Type_t const* m_core;                            // +0x00
    unsigned char m_pad4[0x1c];
    unsigned short m_align;                          // +0x20 (the class_t at +0x1c)
    unsigned short m_pad22;
    unsigned char m_pad24[0x14];
    Type_t const* m_result;                          // +0x38
    unsigned char m_flags3c;                         // +0x3c bit 0 error; bit 1 convention defaulted
    unsigned char m_pad3d[3];
    Id_t* m_id;                                      // +0x40
    unsigned int m_pad44;
};
C1_SIZE(GrammarTypeBuilder, 0x48);

class Declarator_t {                                 // 0x40 bytes, from LIFE_3
    LTCG_ROOTS;
public:
    void TypeSymbol();                                                                      // 0x10a30f50 (this edi)
    Symbol_t* MakeSymbol(lifetime_e life) const;                                            // 0x10a2a530
    Symbol_t* MakeErrorSymbol() const;                                                      // 0x10a255f0
private:
    void CheckFunction();                                                                   // 0x10a30d80 (this esi)
    void CheckAndDecayArray();                                                              // 0x10a30e50 (this esi)
public:
    Id_t* m_id;                                      // +0x00
    Symbol_t* m_sym;                                 // +0x04 the symbol being declared (may be absent)
    unsigned int m_x8;
    GrammarTypeBuilder* m_gtb;                       // +0x0c
    Type_t const* m_type;                            // +0x10
    unsigned int m_sc;                               // +0x14 low 3 bits: signed storage class; bits 14..22 modifiers
    unsigned int m_x18;
    unsigned short m_align;                          // +0x1c
    unsigned short m_pad1e;
    unsigned int m_x20, m_x24;
    unsigned int m_flags28;                          // +0x28 0x1000 / 0x2000: explicit attribute flags
    unsigned int m_x2c;
    int m_kind;                                      // +0x30 declarator kind
    unsigned int m_x34;
    unsigned char m_flags38;                         // +0x38 0x04, 0x08, 0x40 error, 0x80
    unsigned char m_flags39;                         // +0x39 bit 0
    unsigned char m_pad3a[6];
};
C1_SIZE(Declarator_t, 0x40);

bool __fastcall IsArrayOverflow(unsigned long size, unsigned int count, bool isSigned);   // 0x10a31b50
Type_t const* __fastcall hash_type(Type_t* t);                                             // 0x10a43640
void __cdecl error(ErrorNumber2 n, ...);                                                   // 0x10a50590
bool __cdecl warning(int level, WarningNumber n, ...);                                     // 0x10a50aa0
void __cdecl ExtensionUse(WarningNumber w, ErrorNumber2 e, ...);                           // 0x10a2ac90

#define SCV(d) ((int)((d)->m_sc << 29) >> 29)         // the storage class: signed 3-bit field
#define SETSC(d, v) ((d)->m_sc = ((d)->m_sc & ~7u) | ((v) & 7u))
#define SYM(d) ((d)->m_sym ? (d)->m_sym : (d)->MakeSymbol((lifetime_e)-1))

// ---------------------------------------------------------------------------------------------------- code

// @ 0x10a30d80
// regs: this esi
void Declarator_t::CheckFunction()
{
    if (m_kind == 3) {
        m_kind = 7;
        return;
    }
    if (m_kind > 0) {
        if (m_kind < 3) {
            s_StunArray* lvl = &Stun_array[StunDepth];
            error((ErrorNumber2)0x7f0, SYM(this), lvl->m_sym, lvl);
        } else if (m_kind == 4) {
            error((ErrorNumber2)0x812);
        }
    }
    // keep only the calling convention, qualifiers and the like (the low 5 bits of the quals) of the function type
    m_type = hash_type((Type_t*)(unsigned long)(m_type->m_quals & 0x1f));
}

// @ 0x10a30e50
// regs: this esi
void Declarator_t::CheckAndDecayArray()
{
    if (m_type->m_code != 0x4103) {
        Type_t const* elem = m_type->m_base;
        bool check = true;
        if ((elem->m_code >> 10) & 1) {                          // an array of class type
            Type_t const* info = (Type_t const*)((elem->m_sub));
            if (!(((unsigned char*)info)[1] & 1))
                check = false;                                    // incomplete: no size to check
        }
        if (check) {
            unsigned long sz = elem->getSizeofBasicType();
            if (IsArrayOverflow(sz, (unsigned int)m_type->m_val, false))
                error((ErrorNumber2)0x864, 0x7fffffff, 0);
        }
    }
    if (m_kind == 5 || m_kind == 6) {                             // a parameter: an array decays to a pointer
        if (m_type->m_code == 0x4103)
            error((ErrorNumber2)0x9ec);
        Type_t ptr;
        ptr.m_code = 0x102;
        ptr.m_quals = 0;
        ptr.m_base = m_type->m_base;
        ptr.m_sub = 0;
        ((unsigned long*)&ptr)[3] = 0;
        ((unsigned long*)&ptr)[4] = 0;
        m_type = hash_type(&ptr);
    } else if ((m_sc & 7) != 7) {
        m_flags38 |= 0x80;
        if (m_type->m_code != 0x4103 && m_type->m_base == 0)
            m_flags39 |= 1;
    }
}

// @ 0x10a30f50
// regs: this edi
void Declarator_t::TypeSymbol()
{
    int sc;
    if ((m_kind == 2 || m_kind == 1)
        && ((sc = SCV(this)) == -4 || sc == -3 || sc == 3 || sc == 1 || sc == -1
            || (((m_sc >> 16) & 1) | (((m_sc >> 17) & 1) << 1)))) {
        error((ErrorNumber2)0x817, SYM(this));
        m_sc |= 8;
        m_flags38 |= 0x40;
    }
    if (!m_type) {
        m_type = m_gtb->m_result;
        if (m_gtb->m_flags3c & 1)
            m_flags38 |= 0x40;
        unsigned short code = m_type->m_code;
        if ((code & 0x103) == 0x101)
            CheckFunction();
        else if ((code & 0x10f) == 0x103 && code != 0x8103)
            CheckAndDecayArray();
        Type_t const* t = m_type;
        if (!(t->m_code & 0x100)) {
            sc = SCV(this);
            if (sc != -1) {
                if (!((t->m_code >> 6) & 1)) {
                    if (sc != 1 && ((t->m_code >> 10) & 1)) {
                        Type_t const* info = t->m_sub;
                        if (!(((unsigned char*)info)[1] & 1) && m_kind != 4 && m_kind != 6 && m_kind != 5) {
                            error((ErrorNumber2)0x81f, MakeErrorSymbol(), t, info);
                            m_type = DefaultIntType;
                        }
                    }
                    goto align;
                }
                if (m_kind != 4 && m_kind != 6 && m_kind != 0xb) {    // a void object
                    error((ErrorNumber2)0x886, m_id);
                    GrammarTypeBuilder* g = (GrammarTypeBuilder*) new (LIFE_3) char[0x48];
                    memset(g, 0, 0x48);
                    g->m_id = m_id;
                    m_gtb = g;
                    g->m_core = DefaultIntType;
                    g->FinishType();
                    m_type = m_gtb->m_result;
                }
            }
        } else {
        align:
            Type_t const* t2 = m_type;
            if (!(t2->m_code & 0x100)) {
                while ((t2->m_code & 0x10f) == 0x103)
                    t2 = t2->m_base;
                unsigned short al = m_gtb->m_align;
                if (al == 0 && ((t2->m_code >> 10) & 1))
                    al = ((Symbol_t const*)t2)->get_align();
                if (m_align < al)
                    m_align = al;
            }
        }
        if (!m_type)
            m_type = m_sym->m_type;
    }
    if (m_flags38 & 0x40)
        m_sc |= 8;

    if (m_kind == 7 || m_kind == 8) {                             // a function declarator
        if (!(m_gtb->m_flags3c & 2)) {
            Id_t* id = m_id;
            Symbol_t* s;
            int num;
            bool entry = ((id->m_flags >> 29) & 1);
            if ((entry && id == g_idEntry0) || id == g_idEntry3) {
                if (PC_fGr || PC_fGz) {
                    m_type = m_type->SubstituteCallingConvention(1);
                    s = SYM(this);
                    num = 0xcb;
                    warning(3, (WarningNumber)7, s, num);
                }
            } else if (((entry && id == g_idEntry1) || id == g_idEntry2 || id == g_idEntry4)
                       && !(PC_fGz || PC_fWarnClr)) {
                m_type = m_type->SubstituteCallingConvention(1);
                s = MakeErrorSymbol();
                num = 0xcc;
                warning(3, (WarningNumber)7, s, num);
            }
        }
        if ((m_flags38 & 8) && *(int*)m_type->m_sub == 0)
            m_type = m_type->AddProperty(0);
        switch (SCV(this)) {
        case 3:
            if (((m_sc >> 17) & 1) || (m_sc & 0x10000)) {
                error((ErrorNumber2)0x899, MakeErrorSymbol());
                m_sc = (m_sc & ~6u) | 1;
                m_sc |= 0x20;
            }
            if (BlockScope) {
                ExtensionUse((WarningNumber)0x8db, (ErrorNumber2)(unsigned long)MakeErrorSymbol());
                m_sc = (m_sc & ~6u) | 1;
                m_sc |= 0x20;
            }
            return;
        case -4:
        case -3:
            warning(1, (WarningNumber)0x2a, SYM(this));
            // fall through
        case 0:
        case 2:
            m_sc = (m_sc & ~6u) | 1;
            m_sc |= 0x20;
            return;
        case -1:
            if (m_flags38 & 8) {
                error((ErrorNumber2)0x817, MakeErrorSymbol());
                m_sc = (m_sc & ~6u) | 1;
            }
            m_kind = 3;
            return;
        default:
            return;
        }
    }

    unsigned int what = 0;
    if (m_flags28 & 0x2000) {
        m_flags28 &= 0xffffcfff;
        what = 0x128;
    } else if (m_flags28 & 0x1000) {
        m_flags28 &= 0xffffefff;
        what = 0x121;
    }
    if (what) {
        if (m_kind == 6)
            error((ErrorNumber2)0xaaf, what);
        else if (m_kind == 4)
            error((ErrorNumber2)0xab0, what);
        else
            error((ErrorNumber2)0x981, SYM(this), what);
    }

    if (m_kind == 4) {
        int e;
        switch (SCV(this)) {
        case 1:  e = 0xb0; break;
        case 3:  e = 0xaf; break;
        case -4: e = 0xae; break;
        case -3: e = 0xb1; break;
        case -1: e = 0xb2; break;
        default: e = 0x86; break;
        }
        m_sc &= ~7u;
        if (e != 0x86)
            error((ErrorNumber2)0xab0, e);
    }

    if (m_kind == 5 || m_kind == 6 || m_kind == 0xb) {            // parameters
        sc = SCV(this);
        if (sc != -3) {
            if (sc != 0)
                warning(1, (WarningNumber)0x2a, SYM(this));
            SETSC(this, 4);
        }
        unsigned int v = m_sc;
        if ((m_flags28 & 0x1000) || ((v >> 15) & 1) || ((v >> 16) & 1) || ((v >> 17) & 1) || ((v >> 14) & 1)
            || ((v >> 22) & 1) || ((v >> 20) & 1)) {
            warning(1, (WarningNumber)0x2a, SYM(this));
            m_sc = 0; m_x18 = 0; m_align = 0; m_pad1e = 0; m_x20 = 0; m_x24 = 0; m_flags28 = 0;
            SETSC(this, 4);
        }
    } else if (m_kind == 3) {
        if (!(PchS_flags_af8c & 0x4000)) {
            sc = SCV(this);
            if (sc == -4 || sc == -3) {
                warning(1, (WarningNumber)0x2a, MakeErrorSymbol());
                m_sc = (m_sc & ~5u) | 2;
            } else if (sc == 0) {
                if (((m_flags38 & 0x80) && (m_flags39 & 1) && !(m_flags38 & 4)) || ((m_sc >> 17) & 1))
                    m_sc = (m_sc & ~6u) | 1;
                else
                    m_sc = (m_sc & ~5u) | 2;
            }
        } else if ((m_sc & 7) == 0) {
            if (!(PchS_flags_af8c & 0x10))
                m_sc = ((m_sc >> 17) & 1) ? ((m_sc & ~6u) | 1) : ((m_sc & ~3u) | 4);
            else
                m_sc = (m_sc & ~5u) | 2;
        }
    }

    if (SCV(this) == 3 && (((m_sc >> 17) & 1) || (m_sc & 0x10000))) {
        error((ErrorNumber2)0x899, SYM(this));
        m_sc &= 0xfffcffff;
        m_sc |= 8;
    }
    if ((((m_sc >> 17) & 1) || (m_sc & 0x10000)) && (PchS_flags_af8c & 0x4000) && (m_sc & 7) != 1)
        error((ErrorNumber2)0x817, SYM(this));
}
