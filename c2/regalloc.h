// The register allocator: color.obj (the priority-based colourer, src/c2/color.c), colormd.obj (Cmd*: its
// machine-dependent half), globregs.obj (Grg*: building GLOBREGs), regasg.obj, fpreg.obj. Spec: docs/c2/regalloc.md.
// Prototype comments: VA, then the registers c2.dll's LTCG gave the arguments in order ("stack" = on the stack;
// "dropped" = an argument LTCG removed).
// Included by c2.h; include c2.h, not this file.
#ifndef C2_REGALLOC_H
#define C2_REGALLOC_H
#ifdef __cplusplus
extern "C" {
#endif

/* Physical-register preference: a list per GLOBREG (Spillcosts, ChoosePhysReg). regalloc.md 2.2 */
typedef struct PREF {
    struct PREF* next;          // 0x00
    SYM*  reg;                  // 0x04 &RegSym[n]
    int   count;                // 0x08 copies with that register
} PREF;

/* One live range of a register candidate (GrgNewGlobreg 10b5b7b0). Shares its header with SYM: +4 kind (2 here,
 * 1 for RegSym entries), +8 self. Operands' TREG.reg point at it after RewriteAsGlobregs. regalloc.md 2.2 */
typedef struct GLOBREG {
    SYM*  sym;                  // 0x00 the variable
    u8    kind;                 // 0x04 = 2 (SK_GR)
    u8    fl5;                  // 0x05 1 new, 2 split handled, 4 must-enregister / not foldable, 8 no recalc,
                                //      0x40 deferred once, 0x80 needs a byte register
    u8    fl6;                  // 0x06 Spillcosts scratch: 8 on the died list, 0x10 referenced in this block
    u8    f07;
    struct GLOBREG* self;       // 0x08
    int   prio;                 // 0x0c sort key (3.2)
    SYM*  color;                // 0x10 0 = uncoloured, else &RegSym[reg]; split batch bit in ColProcessSplitGlobregs
    struct GLOBREG* next;       // 0x14 SortedGlobregs link; before sorting a tuple (DoFoldDef, GR_TUP14)
    union {
        struct GLOBREG* prev;   // 0x18 SortedGlobregs back link
        int   blkcost;          //      Spillcosts: cost in the current block
    } u18;
    u32   id;                   // 0x1c bit number in the globreg SBVs; also in LEAFHDR.globId of its leaves
    SBV*  avail;                // 0x20 registers still allowed
    int   nrefs;                // 0x24
    BLOCK* firstBlk;            // 0x28
    BLOCK* lastBlk;             // 0x2c
    struct GLOBREG* hashNext;   // 0x30 GlobregHash chain / FreeGlobs link
    u8    nEnter;               // 0x34
    u8    pad35[3];
    PREF* prefs;                // 0x38
    TUPLE* lastDef;             // 0x3c
    int   benefit;              // 0x40
    u32   defOrd;               // 0x44
} GLOBREG;
IL_CHK(GLOBREG, sizeof(GLOBREG) == 0x48);

typedef struct DEFLIST { struct DEFLIST* next; TUPLE* tup; } DEFLIST;   // getmem(7, 8); FreeDefListNodes
// Block list node of ColProcessSplitGlobregs (getmem(7, 0x14); free list FreeBlockListNodes)
typedef struct BLKLIST {
    struct BLKLIST* next;       // 0x00
    struct BLKLIST* prev;       // 0x04
    BLOCK* block;               // 0x08
    SBV*  regsIn;               // 0x0c saved BLOCK.regsIn
    SBV*  regsOut;              // 0x10 saved BLOCK.regsOut
} BLKLIST;
// Globreg list node (getmem(7, 8); free list FreeGlobListNodes): a split point's globregs after CreateGenAndKill
typedef struct GLOBLIST { struct GLOBLIST* next; GLOBREG* g; } GLOBLIST;
// Union-find node of NewLiveRanges: one connected piece of a split globreg (getmem(7, 0xc); FreeComponents)
typedef struct COMPONENT {
    struct COMPONENT* next;     // 0x00 allocation list
    struct COMPONENT* parent;   // 0x04 union-find parent (0 = root)
    u32   id;                   // 0x08 id of the piece's new globreg
} COMPONENT;
typedef struct SBVLIST { struct SBVLIST* next; SBV* set; } SBVLIST;     // region list node (InsertAdditionalSplits)
// split list node (SplitList 0x10d0d69c): +4 = the def tuple a split was made for [I size]
typedef struct SPLITNODE { struct SPLITNODE* next; TUPLE* tup; } SPLITNODE;

/* Accessors kept from color.c's first pass. The fields are named in il.h now (BLOCK 0x24..0x5c, SYM 0x34..0x5c,
 * LEAFHDR.globId/pair, LOOP.exits/varsRef); CB()/RS() are plain casts. */
#define CB(b)           ((BLOCK*)(b))
#define RS(s)           ((SYM*)(s))
#define LOOPDEPTH(b)    ((b)->f17e)                         // BLOCK+0x17e loop nest level (regalloc.md 2.3)
#define SPLIT_DONE(t)   (*(u8*)&(t)->u.split.i.seqno)       // split point's set already turned into a list
#define SPLIT_GLOBS(t)  ((t)->u.split.i.x24.globs)          // GLOBLIST of the split point's globregs
#define SPLIT_MASK(t)   ((t)->u.split.f28)                  // their batch bits
#define LEAF_GLOBID(l)  ((l)->u.leaf.globId)                // leaf+0x10: id of the leaf's globreg
#define LEAF_F10(l)     ((l)->u.leaf.stack_bias)            // leaf+0x10 (cleared by CorrectDeadBits)
#define LEAF_PAIR(l)    ((l)->u.leaf.pair)                  // DoFoldDef: leaf+0x10 as a second reg leaf
#define RA_HOMEIDX(s)   ((s)->vinfo)                        // SYM+0x34: ptr to the variable's index
#define RA_CANON(s)     ((s)->canon)                        // SYM+0x38: canonical sym
#define GR_TUP14(g)     (*(TUPLE**)&(g)->next)              // GLOBREG+0x14 before sorting: a tuple (DoFoldDef)
#define LOOP_EXITS(l)   ((l)->exits)                        // LOOP+0x24
#define LOOP_F24(l)     (*(void**)&(l)->exits)              // LOOP+0x24 (RewriteAsReal: ->+4 == 0 test)
#define LOOP_SBV38(l)   ((l)->varsRef)                      // LOOP+0x38 SBV of variable indexes

/* ---- color.obj data (VAs from the PDB publics) ------------------------------------------------------------ */
extern GLOBREG* SortedGlobregs;             // 0x10d1508c
extern GLOBREG* GlobregHash[0x400];         // 0x10d15090 by id & 0x3ff, chained through hashNext
extern SBV*     UpdatePrefsBv;              // 0x10d15088
extern int      ChoosePhysReg_weights[0x5d];// 0x10d14f10
extern SBV*     NewGlobregs[7];             // 0x10d12278 per register class
extern u32      NextGlobregNum;             // 0x10d12270
extern GLOBREG* FreeGlobs;                  // 0x10d0d7d8
extern SBV*     AvailPhysRegs[7];           // 0x10d0fa18
extern int      MaxPhysRegs[7];             // 0x10d0dd58
extern int      regAvail[9];                // 0x10d0f9f0
extern const int* RegOrders[7];             // 0x10ce5a08
extern int      RegClass[];                 // 0x10cf6528 [I type] register class by register number
extern void*    FreeBlockListNodes;         // 0x10d0d680 [I type]
extern void*    FreeDefListNodes;           // 0x10d0d684 [I type]
extern void*    FreeGlobListNodes;          // 0x10d0d688 [I type]
extern void*    FreeComponents;             // 0x10d0d68c [I type]
extern SBV*     NeedNewLives;               // 0x10d0d690 next split set (SpillObvious subtracts from it, frees it)
extern int      NoColoring;                 // 0x10d0d694
extern void*    PhysSumbDefs;               // 0x10d0d698 [I type]
extern void*    SplitList;                  // 0x10d0d69c [I type]
extern int      NumBlocks;                  // 0x10d16090
extern SBV*     HighBytePseudos;            // 0x10d15084 [I type]
extern SBV*     ByteAbleRegs;               // 0x10d0dd50 (SbvCreateFrom source: HandleCurrUncolorable)
extern SBV*     UnByteAbleRegs;             // 0x10d0dd54
extern int      InFpColor;                  // 0x10d0f8f8
extern int      DoubleAlignThreshold;       // 0x10d0dd90
extern int      SingleBlockLoops;           // 0x10d0d7dc

// ColGetGlobreg 10b18870 as inlined by LTCG into ChoosePhysReg (same body, ICE line 0x1b37)
__forceinline static GLOBREG* ColGetGlobregInl(u32 id)
{
    GLOBREG* g;
    for (g = GlobregHash[id & 0x3ff]; g; g = g->hashNext)
        if (g->id == id)
            return g;
    C2_ICE(C2_SRCDIR L"color.c", 0x1b37);
}

/* ---- color.obj's functions, in address order ------------------------------------------------------------- */
void __fastcall Color(FUNC* f);  // 10b0cf40
SBV* __fastcall SpillOrDefer(GLOBREG* g, FUNC* f, int unused);  // 10b0d690 (ecx, eax)
SBV* __fastcall HandleCurrUncolorable(int cls, GLOBREG* g);  // 10b0d830 (eax, stack)
void __fastcall CreateBlockBvs(FUNC* f);  // 10b0d990 (eax)
void __fastcall FoldTooCheapDefs(FUNC* f, SBV* globs);  // 10b0da80 (eax, stack)
SBV* __fastcall InitialSplitPoints(FUNC* f, int cls, SBV* globs, int maxRegs);  // 10b0ded0 (stack)
void __fastcall SubsumePseudos(int unused, DEFLIST* copies);  // 10b0f550 (stack)
int __fastcall GlobregDeemedDead(TUPLE* leaf, TUPLE* regLeaf, DEFLIST* copies);  // 10b0fc40 (eax, edx, stack)
void __fastcall SubsumeGlobregs(FUNC* f, SBV** newGlobregs);  // 10b0fdb0 (eax, stack)
void __fastcall Spillcosts(FUNC* f, int cls, SBV* set);  // 10b10420 (stack)
void __fastcall SpillObvious(FUNC* f, int cls, SBV* set, SBV* splits);  // 10b11560 (stack; cls dropped)
SBV* __fastcall OrderGlobregs(FUNC* f, int cls, SBV* splits);  // 10b11770 (stack; f dropped)
GLOBREG* __fastcall InsertInList(GLOBREG* g, GLOBREG* list);  // 10b11970 (eax, edi)
GLOBREG* __fastcall InsertByBenefit(int unused, GLOBREG* g);  // 10b119f0
GLOBREG* __fastcall RemoveSplitGlobregs(int unused);  // 10b11ad0
void __fastcall ColProcessSplitGlobregs(FUNC* f, SBV* splits, int cls);  // 10b11b20 (stack)
u32 __fastcall CreateGenAndKill(BLKLIST* head, SBV* splits);  // 10b11f30 (stack)
void __fastcall ComputeNewLiveness(BLKLIST* head, BLKLIST* tail, u32 any);  // 10b122d0 (stack)
void __fastcall NewLiveRanges(GLOBREG* g);  // 10b12480 (stack)
void __fastcall FlagSplitAppears(FUNC* f, BLKLIST* n);  // 10b129a0 (stack)
void __fastcall RewriteSplitGlobregs(FUNC* f, BLKLIST* head, SBV* newset);  // 10b12d20 (stack)
GLOBREG* __fastcall InsertNewGlobregs(SBV* set, int cls);  // 10b133e0 (eax; cls dropped)
SBV* __fastcall InsertSplitPoints(FUNC* f, GLOBREG* g, int cls, SBV* all, SBV* neighbors, SBV* split, int maxRegs);
    // 10b13460 (stack x7)
void __fastcall ChoosePhysReg(SBV* neighbors, GLOBREG* g, int cls);  // 10b14b70 (eax, stack, stack)
void __fastcall FlagAsNotReallyLastUseEasy(TUPLE* t, GLOBREG* g);  // 10b15280 (eax, edi)
void __fastcall FlagAsNotReallyLastUseHard(TUPLE* t, GLOBREG* g);  // 10b152d0 (eax, stack)
SBV* __fastcall UpdateAffectedGlobregs(int cls, FUNC* f, GLOBREG* g, SBV* neighbors, SBV* splits);
    // 10b15470 (eax, stack x4)
void __fastcall InsertAdditionalSplits(FUNC* f, SBV* set, SBV* regs);  // 10b15d50 (stack)
void __fastcall BlockSplits(BLOCK* b, GLOBREG* g, SBV* regs);  // 10b16360 (stack)
void __fastcall InsertAdditionalSplitsOne(GLOBREG* g, SBV* regs);  // 10b16720 (stack)
int __fastcall BlockSplitsOne(GLOBREG* g, BLOCK* b, SBV* set, int mode, SBV* regs);  // 10b16bd0 (stack x5)
void __fastcall Spill(FUNC* f, GLOBREG* g);  // 10b17220 (stack)
void __fastcall RewriteAsReal(FUNC* f);  // 10b178e0 (stack)
SYM* __fastcall SpillPseudo(FUNC* f, int cls, TUPLE* t, SBV* pinned);  // 10b17bc0 (stack)
TUPLE* __fastcall ColMakeSplitPoint(TUPLE* at, SBV* live, SBV* minus, SBV* plus);
    // 10b185d0 (ecx, eax, stack, stack)
void __fastcall ColMakeSplitPointOne(u32 id, TUPLE* at);  // 10b18700 (eax, stack)
void __fastcall ColRemoveGlobregFromHashTable(GLOBREG* g, int unsort);  // 10b18790 (edi, stack)
GLOBREG* __fastcall ColGetGlobreg(u32 id);  // 10b18870
void __fastcall CorrectDeadBits(FUNC* f, int unused);  // 10b188b0 (stack)
int __fastcall UsedAgain(TUPLE* leaf);  // 10b18fb0 (eax)
int __fastcall UsedAgainPhysreg(TUPLE* leaf);  // 10b18fe0
SBV* __fastcall ProcessFoldableDefs(DEFLIST* defs, int x);  // 10b19030 (stack)
int __fastcall ComputeFoldLegalityAndWorth(TUPLE* def, GLOBREG* g, SBV* comps, int extra);  // 10b191e0 (stack)
void __fastcall DoFoldDef(TUPLE* def, TUPLE* leaf, GLOBREG* g);  // 10b195e0 (edx, stack, stack)
int __fastcall BetterToDefer(GLOBREG* g);  // 10b19de0 (eax)
int __fastcall FoldAwaySplitGlobreg(GLOBREG* g);  // 10b19ed0 (stack)
int __fastcall ComponentKilled(TUPLE* from, SYM* sym, TUPLE* to, GLOBREG* g);  // 10b19fe0 (eax, ebx, stack, stack)
void __fastcall TryToRecalc(GLOBREG* g);  // 10b1a180 (stack)
int __fastcall CanRecalc(TUPLE* def);  // 10b1b1b0 (edi)
int __fastcall UsesNonGlobregRegs(TUPLE* t);  // 10b1b230
DEFLIST* __fastcall ColGetNewDefList(void);  // 10b1b260
void __fastcall ForceNoAirlocks(GLOBREG* g);  // 10b1b280 (stack)
void __fastcall ForceSingleBlockLives(GLOBREG* g);  // 10b1b3b0 (stack)
int __fastcall RestrictToReg(GLOBREG* g);  // 10b1b430 (stack)
int __fastcall IsFoldWorthIt(GLOBREG* g, TUPLE* def, TUPLE* end);  // 10b1b550 (stack)
int __fastcall HoistOutOfLoop(LOOP* loop, TUPLE* save, SYM* sym, FUNC* f);  // 10b1b660
int __fastcall CanColorPseudoreg(TUPLE* t, GLOBREG* pseudo, SYM* reg);  // 10b1b920 (stack x3)
int __fastcall NoOverlappingEnregisterableSyms(SYM* s);  // 10b1bb90
TUPLE* __fastcall ColCheckForOneInstrLife(GLOBREG* g);  // 10b1bbe0 (stack)


/* ---- colormd.obj ------------------------------------------------------------------------------------------ */
int __fastcall CmdGetNumIntRegs(FUNC* f);                                   // 0x10c23380 regs: edx
TUPLE* __fastcall CmdInsertEnter(SYM* sym, GLOBREG* g, TUPLE* t);           // 0x10c235c0 regs: eax, stack, stack
TUPLE* __fastcall CmdInsertExit(SYM* sym, GLOBREG* g, TUPLE* t);            // 0x10c236b0 regs: stack
int __fastcall CmdLoadCost(SYM* sym);                                       // 0x10c23740
int __fastcall CmdSubCost(TUPLE* t, SYM* sym);                              // 0x10c237c0 regs: eax, edi
int __fastcall CmdCanDirectSubstitute(TUPLE* t, TUPLE* leaf);               // 0x10c23980 regs: ecx, eax
void __fastcall CmdUpdateCost(GLOBREG* g, TUPLE* t, BLOCK* b);              // 0x10c242d0 regs: edx, stack, stack
int __fastcall CmdGetEBPCostBenefit(BLOCK* b, SBV* live, int* benefit);     // 0x10c24410
int __fastcall CmdCanFoldDef(TUPLE* t);                                     // 0x10c24550 regs: eax
SBV* __fastcall CmdGetComponents(TUPLE* def, int* count, int x);            // 0x10c24590 regs: eax, ebx, stack
int __fastcall CmdIsLegalFold(TUPLE* memref, TUPLE* leaf, int nsrc);        // 0x10c24660 regs: eax, edx, esi
void __fastcall CmdDoFoldDef(TUPLE* t, TUPLE* def, TUPLE* leaf);            // 0x10c246d0 regs: ecx=t, stack def, eax=leaf
int __fastcall CmdNoFoldBenefit(TUPLE* def, TUPLE* memref);                 // 0x10c24900 regs: ecx, eax
int __fastcall CmdTooCheapDef(TUPLE* t);                                    // 0x10c24990
int __fastcall CmdCanFoldTooCheapDef(TUPLE* leaf, TUPLE* t);                // 0x10c24a20
void __fastcall CmdSpillImmedBytes(GLOBREG* g);                             // 0x10c25470 regs: esi
void __fastcall CmdFoldCheapAdd(TUPLE* t, GLOBREG* g);                      // 0x10c25630
TUPLE* __fastcall CmdSpillSingleUse(TUPLE* leaf, TUPLE* t);                 // 0x10c25830 regs: esi, stack
TUPLE* __fastcall CmdSpillSingleDef(TUPLE* t, TUPLE* leaf);                 // 0x10c25900 regs: stack
SBV* __fastcall CmdSubstDef(GLOBREG* g, u32 id, SBV* spilled);              // 0x10c25df0 regs: stack
void __fastcall CmdSetConstraints(GLOBREG* g);                              // 0x10c25fb0 regs: esi
void __fastcall CmdClearByteConstraints(BLKLIST* head);                     // 0x10c26340 regs: eax
int __fastcall CmdCanDoubleAlign(FUNC* f);                                  // 0x10c263e0 regs: eax
void __fastcall CmdSetDoubleAlignFlags(FUNC* f);                            // 0x10c26430 regs: eax

/* ---- globregs.obj ----------------------------------------------------------------------------------------- */
void __fastcall GrgAirlockEnterloads(FUNC* f, BLOCK* b, int flag);          // 0x10b59320 regs: stack
TUPLE* __fastcall GrgChangeRegToImmed(TUPLE* t, TUPLE* leaf, int unused);   // 0x10b599b0 regs: stack (3rd dropped)
GLOBREG* __fastcall GrgNewGlobreg(SYM* s);                                  // 0x10b5b7b0 regs: eax
void __fastcall GrgPropagateSetsForwards(FUNC* f, int x);                 // 0x10b57da0 regs: stack
void __fastcall GrgPropagateSetsBackwards(FUNC* f);                        // 0x10b57fd0 regs: stack
void __fastcall GrgUpdateLoopRefs(LOOP* l, SYM* sym);                       // 0x10b5bb20 regs: stack

/* ---- regasg.obj / fpreg.obj ------------------------------------------------------------------------------- */
int __fastcall RegFindInDstList(SYM* reg, TUPLE* t);                        // 0x10bdb210 regs: ecx, eax
int __fastcall RegFindInSrcList(SYM* reg, TUPLE* t);                        // 0x10bdb240 regs: ecx, eax
void __fastcall FPPeeps(FUNC* f);                                           // 0x10c2c410 regs: stack
SBV* __fastcall BvGF0ToGF7(void);                                           // 0x10c2f3a0
SBV* __fastcall BvST0ToST7(void);                                           // 0x10c2f440
void __fastcall FPColor(FUNC* f);                                           // 0x10c33550 regs: stack

#ifdef __cplusplus
}
#endif
#endif
