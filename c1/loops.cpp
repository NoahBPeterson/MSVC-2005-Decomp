// loops.obj: loop bookkeeping for lowering a loop to IL: loop_start pushes the start/continue/break label
// stacks and emits the loop's head, loop_end emits the back edge and pops them.
// Status: src/c1/loops.md.
#include "c1.h"

#define C1_FILE "loops.c"

/* local declarations: to merge into the shared headers */
enum NA_TYPE { };
enum OPTYPE { };
enum PRAGMA_TYPE { };
struct s_tree {
    unsigned char m_x00[4];
    unsigned char m_f4;                              // +0x04 bit 0: label is referenced
};
struct s_stack {                                     // one entry of the Start / Continue / Break stacks, from LIFE_4
    s_stack* m_next;                                 // +0x00
    s_tree* m_label;                                 // +0x04
};
class CurrentTreeWalker {                            // 0x10abc5e0
public:
    s_tree* m_label;                                 // +0x00 where op_toil's output goes
    unsigned char m_x04[4];
    bool m_fCond;                                    // +0x08
};
extern CurrentTreeWalker currentTreeWalker;                                                // 0x10abc5e0
extern int Stack_depth;                                                                    // 0x10ab5e74
extern s_stack* Start;                                                                     // 0x10ab5f48
extern s_stack* Continue;                                                                  // 0x10ab5f54
extern s_stack* Break;                                                                     // 0x10ab5f5c

s_tree* __fastcall MakeMyLabel(NA_TYPE);                                                   // 0x10a29aa0
void __fastcall ttoil(s_tree*);                                                            // 0x10a3a250
void __fastcall op_toil(OPTYPE, s_tree*);                                                  // 0x10a3b090
void __fastcall LabelToil(s_tree*);                                                        // 0x10a3b8b0
void __fastcall cbranch(s_tree*, s_tree*, int);                                            // 0x10a3b5c0
void __fastcall op_pragma(PRAGMA_TYPE);                                                    // 0x10a3d2a0

void __fastcall loop_start(s_tree*, s_tree*, s_tree*, bool);                               // 0x10a2e030
void __fastcall loop_end();                                                                // 0x10a2e180

// a jump to a label, emitted at the end of the current tree list (the walker is pointed at the label for it)
static void GotoLabel(s_tree* label)
{
    s_tree* saved = currentTreeWalker.m_label;
    bool savedCond = currentTreeWalker.m_fCond;
    currentTreeWalker.m_label = label;
    currentTreeWalker.m_fCond = false;
    op_toil((OPTYPE)0x3a, label);
    currentTreeWalker.m_label = saved;
    currentTreeWalker.m_fCond = savedCond;
}

// for (init; cond; step): init; goto Start; Continue: step; Start: if (!cond) goto Break; ...
// @ 0x10a2e030
// regs: init eax, cond [esp+4], step [esp+8] (the fourth parameter is dead)
void __fastcall loop_start(s_tree* init, s_tree* step, s_tree* cond, bool)
{
    s_stack* s = (s_stack*)HeapManager::ActiveHeaps[LIFE_4].AllocEven(sizeof(s_stack));
    s->m_next = Start;
    Start = s;
    s_tree* l = MakeMyLabel((NA_TYPE)8);
    Stack_depth++;
    s->m_label = l;

    s = (s_stack*)HeapManager::ActiveHeaps[LIFE_4].AllocEven(sizeof(s_stack));
    s->m_next = Continue;
    Continue = s;
    l = MakeMyLabel((NA_TYPE)0xc);
    Stack_depth++;
    s->m_label = l;

    s = (s_stack*)HeapManager::ActiveHeaps[LIFE_4].AllocEven(sizeof(s_stack));
    s->m_next = Break;
    Break = s;
    l = MakeMyLabel((NA_TYPE)0xb);
    Stack_depth++;
    s->m_label = l;
    Break->m_label->m_f4 &= ~1;

    if (init)
        ttoil(init);
    if (step) {
        GotoLabel(Start->m_label);
        LabelToil(Continue->m_label);
        ttoil(step);
        LabelToil(Start->m_label);
    } else {
        Start->m_label = Continue->m_label;
        LabelToil(Continue->m_label);
    }
    if (cond)
        cbranch(cond, Break->m_label, 0);
}

// @ 0x10a2e180
void __fastcall loop_end()
{
    op_pragma((PRAGMA_TYPE)1);
    GotoLabel(Continue->m_label);
    LabelToil(Break->m_label);
    Stack_depth -= 3;
    Start = Start->m_next;
    Continue = Continue->m_next;
    Break = Break->m_next;
    if (Stack_depth == 0)
        HeapManager::ActiveHeaps[LIFE_4].Reset();
}
