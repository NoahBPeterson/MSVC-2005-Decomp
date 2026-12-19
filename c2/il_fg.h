// c2.dll (cl 14.00.50727.762) flow-graph family: generic graph, basic block, arc, loop trees, EH regions, DAG.
// Spec and evidence: docs/c2/il_fg.md. Offsets are byte offsets on x86 (4-byte pointers).
// A size assert (chk_X) is present only where the allocation size is read from code (CONFIRMED).
// Fields named fNN are touched but not understood. Tuples are struct TUPLE (src/c2/tuple.h, see il_tuple).
#ifndef IL_FG_H
#define IL_FG_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef long long i64;

struct TUPLE;
struct BV;                 /* bit vector, src/c2/bitvect.h: {u32 *bits; u8 heap; u24 nbits} */
struct GRNODE;
struct GREDGE;

/* ---------------------------------------------------------------------------------------------
 * Generic graph (graph.obj). One header type serves the flow graph (FUNC+0x08), the DAG
 * (_DagGraph) and the tail-merge DAGs in fgopt.obj. Node and edge sizes are per graph.
 * Allocation: GrAddNode@4 10b5cbc0 / GrInsertNode@8 10b5cc10 pop node_free or getmem(heap, node_size);
 * recycled nodes are memset to 0. Edges come from edge_free or getmem(heap, edge_size).
 * ------------------------------------------------------------------------------------------- */
typedef struct GRAPH {
    struct GRNODE *first;       /* 0x00 first node in lexical (= layout) order               CONFIRMED */
    struct GRNODE *last;        /* 0x04 last node; for the flow graph, the exit block        CONFIRMED */
    struct GRNODE *post_first;  /* 0x08 GrInitDFOWalk: first node to finish (postorder head)  CONFIRMED */
    struct GRNODE *dfo_first;   /* 0x0c GrInitDFOWalk: last node to finish = entry = DFO head CONFIRMED */
    u32 heap;                   /* 0x10 getmem heap id                                       CONFIRMED */
    u32 node_size;              /* 0x14 0x1a0 for the flow graph, 0x44 for the DAG            CONFIRMED */
    u32 edge_size;              /* 0x18 0x38 for the flow graph, 0x18 for the DAG             CONFIRMED */
    struct GRNODE *node_free;   /* 0x1c recycled nodes, linked through node->next            CONFIRMED */
    struct GREDGE *edge_free;   /* 0x20 recycled edges, linked through edge->next_succ       CONFIRMED */
} GRAPH;
typedef char chk_GRAPH[sizeof(GRAPH) == 0x24 ? 1 : -1];

/* Flow-graph header as allocated by FgBuildNullFlowGraph@16 10b26a20: getmem(heap, 0x34). */
typedef struct FGRAPH {
    GRAPH g;                    /* 0x00 */
    u32 f24, f28, f2c, f30;     /* 0x24 not written by fg.obj; uses not mapped */
} FGRAPH;
typedef char chk_FGRAPH[sizeof(FGRAPH) == 0x34 ? 1 : -1];

/* Node header common to every graph. */
typedef struct GRNODE {
    struct GRNODE *next;        /* 0x00 lexical next (layout order for blocks)                CONFIRMED */
    struct GRNODE *prev;        /* 0x04 lexical prev                                          CONFIRMED */
    struct GREDGE *preds;       /* 0x08 in-edges, chained by edge->next_pred                  CONFIRMED */
    struct GREDGE *succs;       /* 0x0c out-edges, chained by edge->next_succ                 CONFIRMED */
    struct GRNODE *post_next;   /* 0x10 DFS: parent while walking; afterwards next node in postorder
                                        (= previous node in DFO)                             CONFIRMED */
    union {
        struct GREDGE *dfs_iter;/* 0x14 DFS: next out-edge to try while walking               CONFIRMED */
        struct GRNODE *dfo_next;/* 0x14 afterwards: next node in DFO (reverse postorder)      CONFIRMED */
    } u14;
    u32 flags;                  /* 0x18 bit0 = visited (DFS, reachability); see BLOCK         CONFIRMED */
} GRNODE;
typedef char chk_GRNODE[sizeof(GRNODE) == 0x1c ? 1 : -1];

/* Edge header common to every graph. */
typedef struct GREDGE {
    struct GREDGE *next_succ;   /* 0x00 next out-edge of src                                  CONFIRMED */
    struct GREDGE *next_pred;   /* 0x04 next in-edge of dst                                   CONFIRMED */
    struct GRNODE *src;         /* 0x08                                                       CONFIRMED */
    struct GRNODE *dst;         /* 0x0c                                                       CONFIRMED */
} GREDGE;
typedef char chk_GREDGE[sizeof(GREDGE) == 0x10 ? 1 : -1];

/* ---------------------------------------------------------------------------------------------
 * Flow-graph arc (fg.obj). Size from FGRAPH.g.edge_size = 0x38 (FgBuildNullFlowGraph).
 * FgAddArc@12 10b28b40 (eax=FUNC, edi=src, esi=dst) PREPENDS to src->succs and to dst->preds.
 * ------------------------------------------------------------------------------------------- */
typedef struct ARC {
    GREDGE e;                   /* 0x00 */
    u32 f10;                    /* 0x10 cleared on create; carried over by FgChangeSource/Sink   CONFIRMED (meaning INFERRED: arc kind/flags) */
    u32 f14;                    /* 0x14 never initialised by FgAddArc */
    i64 count;                  /* 0x18 POGO/edge weight (FgWeightGraph sums preds into BLOCK.count) CONFIRMED */
    u8  count_valid;            /* 0x20 1 when count holds a profile/derived count                CONFIRMED */
    u8  pad21[3];
    int number;                 /* 0x24 -1 on create; FgNumberArcs@4 10b2a7e0 numbers 0..n-1      CONFIRMED */
    u32 f28, f2c, f30, f34;     /* 0x28 unknown (not touched in fg.obj) */
} ARC;
typedef char chk_ARC[sizeof(ARC) == 0x38 ? 1 : -1];

/* ---------------------------------------------------------------------------------------------
 * Basic block (fg.obj). Size from FGRAPH.g.node_size = 0x1a0 (FgBuildNullFlowGraph).
 * The block's tuples are the half-open range [first, end): first is the block's own BLOCK
 * tuple (kind 0x1a, opcode 0x2f3 when made by FgSplitBlock), end is the next block's BLOCK tuple.
 * BLOCK tuple +0x20 points back at the block (tuple.h `block`), LABEL tuple (0x1b) +0x20 too.
 * ------------------------------------------------------------------------------------------- */
typedef struct LOOP LOOP;
typedef struct LPLOOP LPLOOP;
typedef struct BLOCK {
    GRNODE n;                   /* 0x00 next/prev/preds/succs/post_next/dfo_next/flags          CONFIRMED */
                                /*      flags: bit0 visited; 0x01000000 block ends in opcode 0x2c1
                                        (FgBuildBasicBlocks); 0x10000000 inhibits FgFlowOpts merge;
                                        0x18000000 cleared by LgBuildLoopGraph                    CONFIRMED */
    struct TUPLE *first;        /* 0x1c this block's BLOCK tuple                                CONFIRMED */
    struct TUPLE *end;          /* 0x20 next block's BLOCK tuple (exclusive end)                CONFIRMED */
    u8 f24[0x15c - 0x24];       /* 0x24..0x158 not touched by the fg family (dataflow sets of other
                                        passes; see il_pipeline / globopt) */
    struct BV *dom;             /* 0x15c dominators, bit i = block with number i               CONFIRMED */
    struct BV *pdom;            /* 0x160 post-dominators (FgFindPostDominators2 / ...Forward)   CONFIRMED */
    struct BV *dominated;       /* 0x164 blocks this block dominates (FgFindDominatedGraph)     CONFIRMED */
    struct BV *reach;           /* 0x168 reachable set (LgFindReachableGraph)                   CONFIRMED */
    LOOP *loop;                 /* 0x16c innermost Lg loop containing the block (0 = none)      CONFIRMED */
    LPLOOP *lploop;             /* 0x170 innermost Lp natural loop (loop.obj, warnings path)    CONFIRMED */
    u32 f174;                   /* 0x174 */
    int number;                 /* 0x178 DFO number (FgNumberBlocksDFO) or lexical index
                                        (FgNumberBlocksHelper); -1 = unreachable/new            CONFIRMED */
    u8  has_count;              /* 0x17c POGO: count is valid                                   CONFIRMED */
    u8  pad17d;
    short f17e;                 /* 0x17e copied by FgSplitBlock; set by LgFixupTails            CONFIRMED (meaning unknown) */
    short eh_depth;             /* 0x180 try-nesting depth while _SdsuIsValid (FgBuildBasicBlocks);
                                        -1 on new blocks; LgFindLoops marks loops containing a
                                        block with eh_depth != 0                                 CONFIRMED use, name INFERRED */
    u8 f182[0x190 - 0x182];
    i64 count;                  /* 0x190 block weight = sum of incoming ARC.count (FgWeightGraph) CONFIRMED */
    u8 f198[0x1a0 - 0x198];
} BLOCK;
typedef char chk_BLOCK[sizeof(BLOCK) == 0x1a0 ? 1 : -1];

/* ---------------------------------------------------------------------------------------------
 * Loop tree built by LgFindLoops@8 10b86210 (lg.obj): getmem(3, 0x50). FUNC+0x0c = first top loop.
 * ------------------------------------------------------------------------------------------- */
struct LOOP {
    LOOP *next;                 /* 0x00 next sibling (top-level list or parent's child list)    CONFIRMED */
    LOOP *child;                /* 0x04 first child loop                                        CONFIRMED */
    LOOP *parent;               /* 0x08 enclosing loop                                          CONFIRMED */
    BLOCK *nrf_header;          /* 0x0c set for irreducible (NRF) loops only                    CONFIRMED */
    u32 f10;                    /* 0x10 */
    BLOCK *head;                /* 0x14 loop header (entry) block                               CONFIRMED */
    BLOCK *tail;                /* 0x18 back-edge source with the highest number ("bottom")     CONFIRMED */
    u32 f1c[(0x4c - 0x1c) / 4]; /* 0x1c exit-block and landing-pad info (LgFindExitBlocks, LgMakeLandingPad) */
    u32 flags;                  /* 0x4c bit0 irreducible/NRF or contains EH; bit2 contains EH   CONFIRMED */
};
typedef char chk_LOOP[sizeof(LOOP) == 0x50 ? 1 : -1];

/* Natural loops of loop.obj (LpBuildLoopGraph@4 10b87f90, used by FgNaturalLoopRecog for warnings).
 * LpFindNaturalLoop@12 10b88370: getmem(3, 0x18). FUNC+0x10 = first top loop. */
typedef struct LPBLK {          /* getmem(3, 0xc), LpAddBlockToBlockListInDFO@8 10b88530 */
    BLOCK *block;               /* 0x00                                                         CONFIRMED */
    struct LPBLK *next;         /* 0x04 next in DFO (ascending BLOCK.number)                    CONFIRMED */
    struct LPBLK *prev;         /* 0x08                                                         CONFIRMED */
} LPBLK;
typedef char chk_LPBLK[sizeof(LPBLK) == 0x0c ? 1 : -1];
struct LPLOOP {
    LPLOOP *outer;              /* 0x00 loop that owned the header before (enclosing)           INFERRED */
    LPLOOP *child;              /* 0x04 first inner loop                                        CONFIRMED */
    LPLOOP *sibling;            /* 0x08 next loop in the same child list                        CONFIRMED */
    LPBLK *blocks;              /* 0x0c member blocks sorted by DFO number                      CONFIRMED */
    u32 f10;                    /* 0x10 */
    BLOCK *latch;               /* 0x14 block passed in eax (back-edge source)                  INFERRED */
};
typedef char chk_LPLOOP[sizeof(LPLOOP) == 0x18 ? 1 : -1];

/* ---------------------------------------------------------------------------------------------
 * EH region tree (rgn.obj): RgnMakeRegion@16 10bdcd90 getmem(0, 0x60); list node getmem(0, 8).
 * FUNC+0x28 = root (kind 2), FUNC+0x2c = list of all regions.
 * ------------------------------------------------------------------------------------------- */
typedef struct RGNLIST { struct REGION *rgn; struct RGNLIST *next; } RGNLIST;   /* 8 bytes CONFIRMED */
typedef char chk_RGNLIST[sizeof(RGNLIST) == 8 ? 1 : -1];
typedef struct REGION {
    struct TUPLE *begin;        /* 0x00 opening EH tuple                                        CONFIRMED */
    int kind;                   /* 0x04 2 root, 3 try; others from RgnCreateRegionTree cases     CONFIRMED (partial) */
    struct TUPLE *end;          /* 0x08                                                         INFERRED */
    RGNLIST *children;          /* 0x0c appended at tail by RgnPushRegionChild                  CONFIRMED */
    struct REGION *parent;      /* 0x10                                                         CONFIRMED */
    u32 flags;                  /* 0x14 bit0 cleared on create                                  CONFIRMED */
    u32 f18, f1c;
    void *info;                 /* 0x20 try: opening tuple +0x30 (handler descriptor)           CONFIRMED */
    int try_kind;               /* 0x24 0x2cf try: (info->+4 == 1); other try opcode: 2          CONFIRMED */
    u8 f28[0x60 - 0x28];
} REGION;
typedef char chk_REGION[sizeof(REGION) == 0x60 ? 1 : -1];

/* ---------------------------------------------------------------------------------------------
 * Dependence DAG (dag.obj), used by the scheduler and by fgopt tail/head merging.
 * DagCreateGraph@8 10b1bc70: graph context getmem(7, 0x38), node_size 0x44, edge_size 0x18.
 * ------------------------------------------------------------------------------------------- */
typedef struct DAGNODE {
    GRNODE n;                   /* 0x00 ; n.post_next/u14 reused as the ready list (FgDagUseTailNode) */
    struct TUPLE *tup;          /* 0x1c instruction (0 = pseudo node)                           CONFIRMED */
    u32 f20;                    /* 0x20                                                         CONFIRMED (cleared) */
    short npred;                /* 0x24 number of in-edges                                      CONFIRMED */
    short nsucc;                /* 0x26 number of out-edges                                     CONFIRMED */
    short nctl;                 /* 0x28 in-edges with (edge.kind & 0x1f) != 0                   CONFIRMED */
    u8 f2a[0x3a - 0x2a];
    short lex;                  /* 0x3a creation (lexical) order                                CONFIRMED */
    u8  latency;                /* 0x3c _DagGetLatency()                                        CONFIRMED */
    u8  pad3d;
    short func_unit;            /* 0x3e _DagGetFuncUnitID()                                     CONFIRMED */
    u8  flags;                  /* 0x40 bit2 a source operand is kind 2/6, bit3 a dst is         CONFIRMED */
    u8  pad41[3];
} DAGNODE;
typedef char chk_DAGNODE[sizeof(DAGNODE) == 0x44 ? 1 : -1];
typedef struct DAGEDGE {
    GREDGE e;                   /* 0x00 ; GrAddEdge2 APPENDS to both lists (unlike FgAddArc)    CONFIRMED */
    u32 kind;                   /* 0x10 dependence kind bits (true/anti/output/control)          CONFIRMED (bits INFERRED) */
    short f14;                  /* 0x14                                                         CONFIRMED */
    u8  f16;                    /* 0x16 flags; low 5 bits counted in DAGNODE.nctl                CONFIRMED */
    u8  pad17;
} DAGEDGE;
typedef char chk_DAGEDGE[sizeof(DAGEDGE) == 0x18 ? 1 : -1];

/* Function fields used by this family (FUNC is mapped by il_sym / il_pipeline). */
/*   FUNC+0x08 FGRAPH*  flow graph                          CONFIRMED (every Fg* function)          */
/*   FUNC+0x0c LOOP*    Lg loop tree                        CONFIRMED (LgFindLoops)                 */
/*   FUNC+0x10 LPLOOP*  Lp loop tree                        CONFIRMED (LpBuildLoopGraph)            */
/*   FUNC+0x28 REGION*  EH region tree root                 CONFIRMED (RgnCreateRegionTree)         */
/*   FUNC+0x2c RGNLIST* all regions                         CONFIRMED (RgnMakeRegion)               */
/*   FUNC+0x44 int      line-number base for tuple+0x14     CONFIRMED (FgBreakFallThrough)          */
/*   FUNC+0xac u32      flags; 0x2000 skips PostCodegen FgDoLateFlowOpts, 0x100000 EH present      */

#endif
