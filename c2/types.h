// c2.dll record types first written in module drafts (src/c2/<obj>.c), merged here by
// work/decomp/integ/merge_decls.py. One definition per name; where modules disagreed, merge_report.txt says whose
// layout was kept. Fold a type into il.h (with IL_AT checks) when its fields are confirmed. Included from c2.h.
#ifndef C2_TYPES_H
#define C2_TYPES_H
#ifdef __cplusplus
extern "C" {
#endif
#include <stdio.h>

// ---- macros these types use
#define DEF_ARRAY(name, T, N) typedef struct name { GBUF b; T inl[N]; u32 count; } name
#define OO_BUCKETS 1000
// utccom
enum { RC_COFF, RC_CONTRIB, RC_COFFSYM, RC_AUXSYM, RC_PUBSYM, RC_EXTFILES, RC_LINKDATA, RC_LINKERROR, RC_UNUSED8, RC_COUNT };

// ---- forward typedefs
typedef struct AGGRPAS AGGRPAS;
typedef struct ALLOTEMP ALLOTEMP;
typedef struct ARGLINK ARGLINK;
typedef struct ARGMAP ARGMAP;
typedef struct ARR4K ARR4K;
typedef struct ASSOCNODE ASSOCNODE;
typedef struct BENEFITNODE BENEFITNODE;
typedef struct BESYMLIST BESYMLIST;
typedef struct BITSET BITSET;
typedef struct BKTARGET BKTARGET;
typedef struct BLKINFO BLKINFO;
typedef struct BLKNEST BLKNEST;
typedef struct BLOCKSTACK BLOCKSTACK;
typedef struct BPHEUR BPHEUR;
typedef struct BTNODE BTNODE;
typedef struct BTREE BTREE;
typedef struct CALLEE CALLEE;
typedef struct CAND CAND;
typedef struct CANDS CANDS;
typedef struct casenode_st CASENODE;     // 15.00 casenode_st; getmem(7, 0x48) in PtInlFinishRemainder
typedef struct CC2 CC2;
typedef struct CCOFF CCOFF;
typedef struct CCOFFAuxSym CCOFFAuxSym;
typedef struct CCOFFSym CCOFFSym;
typedef struct CControlBlock CControlBlock;
typedef struct CControlGraph CControlGraph;
typedef struct CDbgInfoGenerator CDbgInfoGenerator;
typedef struct CDbgSymbol CDbgSymbol;
typedef struct CEnumExternalFilenames CEnumExternalFilenames;
typedef struct CGCALLEE CGCALLEE;
typedef struct CGCALLER CGCALLER;
typedef struct CGCALLSITE CGCALLSITE;
typedef struct CGCSTACK CGCSTACK;
typedef struct CGEDGE CGEDGE;
typedef struct CGINFO CGINFO;
typedef struct CGSITE CGSITE;
typedef struct CGWPA58 CGWPA58;
typedef struct CIINFO CIINFO;
typedef struct CLinkData CLinkData;
typedef struct CLinkError CLinkError;
typedef struct COFF_AUX COFF_AUX;
typedef struct COFF_BIGHDR COFF_BIGHDR;
typedef struct COFF_BUF COFF_BUF;
typedef struct COFF_FILEHDR COFF_FILEHDR;
typedef struct COFF_INIT COFF_INIT;
typedef struct COFF_PHYSSECT COFF_PHYSSECT;
typedef struct COFF_RELOC COFF_RELOC;
typedef struct COFF_RELOCCHUNK COFF_RELOCCHUNK;
typedef struct COFF_SECHDR COFF_SECHDR;
typedef struct COFF_STI COFF_STI;
typedef struct COFF_SYM COFF_SYM;
typedef struct COFF_SYM16 COFF_SYM16;
typedef struct COFF_SYM20 COFF_SYM20;
typedef struct COFF_TMPREC COFF_TMPREC;
typedef struct COFF_VIRTSECT COFF_VIRTSECT;
typedef struct COLOR COLOR;
typedef struct COMEHMARKER COMEHMARKER;
typedef struct COMGUID COMGUID;
typedef struct COMLINEINFO COMLINEINFO;
typedef struct COMMENT COMMENT;
typedef struct COMOBJ COMOBJ;
typedef struct COMPARC COMPARC;
typedef struct CONSTGLOBINFO CONSTGLOBINFO;
typedef struct CONSTPARAMINFO CONSTPARAMINFO;
typedef struct CONS_CELL CONS_CELL;
typedef struct COREXT COREXT;
typedef struct CORSIG CORSIG;
typedef struct CORSIGBLOB CORSIGBLOB;
typedef struct CORSIGNODE CORSIGNODE;
typedef struct CObjectContrib CObjectContrib;
typedef struct CPINFO_ CPINFO_;
typedef struct CPublicSym CPublicSym;
typedef struct CSEVALUE CSEVALUE;
typedef struct CSNODE CSNODE;
typedef struct CSTREAM_GUID CSTREAM_GUID;
typedef union CSTREAM_LARGE CSTREAM_LARGE;
typedef struct CStream CStream;
typedef struct CSymIdCallbackDefault CSymIdCallbackDefault;
typedef struct CVLINE CVLINE;
typedef struct CVLINEARR CVLINEARR;
typedef struct CVRANGE10 CVRANGE10;
typedef struct CV_lvar_addr_range CV_lvar_addr_range;
typedef struct DAGGRAPH DAGGRAPH;
typedef struct DAGREF DAGREF;
typedef struct DATAINIT DATAINIT;
typedef struct DATALIST DATALIST;
typedef struct DBGSYMS DBGSYMS;
typedef struct DBTMPNODE DBTMPNODE;
typedef struct DBTMPREGS DBTMPREGS;
typedef struct DECNAMEINFO DECNAMEINFO;
typedef struct DEFPAIR DEFPAIR;
typedef struct DEFRANGE2_REC DEFRANGE2_REC;
typedef struct DEFRANGE_REC DEFRANGE_REC;
typedef struct DEFROW DEFROW;
typedef struct DEREFPAS DEREFPAS;
typedef struct DFSENT DFSENT;
typedef struct DIFFSIZE DIFFSIZE;
typedef struct DILIST DILIST;
typedef struct DebugSFrameData DebugSFrameData;
typedef struct DebugSLines DebugSLines;
typedef struct DebugSSectionWriter DebugSSectionWriter;
typedef struct DebugSSubsection DebugSSubsection;
typedef struct DebugSSymbols DebugSSymbols;
typedef struct EHAUX EHAUX;
typedef struct EHCATCH EHCATCH;
typedef struct EHCLAUSE EHCLAUSE;
typedef struct EHFINALLY EHFINALLY;
typedef struct EHFLAG EHFLAG;
typedef struct EHFLAGS EHFLAGS;
typedef struct EHFLAGSNODE EHFLAGSNODE;
typedef struct EHINFO EHINFO;
typedef struct EHLIST EHLIST;
typedef struct EHNODE EHNODE;
typedef struct EHTRY EHTRY;
typedef struct EHTRYREC EHTRYREC;
typedef struct EMITNODE EMITNODE;
typedef struct ENCEMIT ENCEMIT;
typedef struct ENTRYLIST ENTRYLIST;
typedef struct EPLIST EPLIST;
typedef struct EXCNODE EXCNODE;
typedef struct EXNODE EXNODE;
typedef struct EXPRLIST EXPRLIST;
typedef struct EXPRTREE EXPRTREE;
typedef struct EXPRTUP EXPRTUP;
typedef struct EXPTRS EXPTRS;
typedef struct EXREC EXREC;
typedef struct FACTHASH FACTHASH;
typedef struct FCOMFORM FCOMFORM;
typedef struct FENODE FENODE;
typedef struct FGDEADLABEL FGDEADLABEL;
typedef struct FILEENT FILEENT;
typedef struct FILEENT_ FILEENT_;
typedef struct FILEMAPLIST FILEMAPLIST;
typedef struct FILENAMESTRINGITEM FILENAMESTRINGITEM;
typedef struct FILTERNODE FILTERNODE;
typedef struct FLEXCAND FLEXCAND;
typedef struct FLOATREC FLOATREC;
typedef struct FPARITHTAB FPARITHTAB;
typedef struct FPBLK FPBLK;
typedef struct FPOKEY FPOKEY;
typedef struct FPOREC FPOREC;
typedef struct FRAMEDATA FRAMEDATA;
typedef struct FSA_TUP4096 FSA_TUP4096;
typedef struct GBUF GBUF;
typedef struct GDFBLK GDFBLK;
typedef struct GEHREC GEHREC;
typedef struct GENSET GENSET;
typedef struct GOPTINIT GOPTINIT;
typedef struct GSNODE GSNODE;
typedef struct GUID_ GUID_;
typedef struct HASHARR HASHARR;
typedef struct HASHENT HASHENT;
typedef struct HASHENTRY HASHENTRY;
typedef struct HA_DEF HA_DEF;
typedef struct HA_INSTR HA_INSTR;
typedef struct HA_LI HA_LI;
typedef struct HA_SYM HA_SYM;
typedef struct HA_SYM_ITER HA_SYM_ITER;
typedef struct HA_TUP HA_TUP;
typedef struct HPAIR HPAIR;
typedef struct HROW HROW;
typedef struct I64LIBENT I64LIBENT;
typedef struct IFENTRY IFENTRY;
typedef struct IFILE IFILE;
typedef struct ILTCGOBJ ILTCGOBJ;
typedef struct ILivenessCallback ILivenessCallback;
typedef struct IMAGE_RELOC IMAGE_RELOC;
typedef struct IMDI IMDI;
typedef struct IMMEDNODE IMMEDNODE;
typedef struct IMPORTNODE IMPORTNODE;
typedef struct INITHDR INITHDR;
typedef struct INITIL INITIL;
typedef struct INITITEM INITITEM;
typedef struct INITREC INITREC;
typedef struct INITSEGNODE INITSEGNODE;
typedef struct INLINECONSTS INLINECONSTS;
typedef struct INLSAVINGS INLSAVINGS;
typedef struct INLWARN INLWARN;
typedef struct INSTRPAIR INSTRPAIR;
typedef struct INSTRROW INSTRROW;
typedef struct INTRINNAME INTRINNAME;
typedef struct INTRINOP INTRINOP;
typedef struct INTRINTAB INTRINTAB;
typedef struct ISymIdCallback ISymIdCallback;
typedef struct ITFCALLLIST ITFCALLLIST;
typedef struct ITFCONSTDEREF ITFCONSTDEREF;
typedef struct ITFEHAUX ITFEHAUX;
typedef struct ITFEHCALL ITFEHCALL;
typedef struct ITFEHCATCH ITFEHCATCH;
typedef struct ITFEHHANDLER ITFEHHANDLER;
typedef struct ITFEHTRY ITFEHTRY;
typedef struct ITFFUNCLET ITFFUNCLET;
typedef struct ITFINITVAL ITFINITVAL;
typedef struct ITFSYM ITFSYM;
typedef struct ITFSYMNUM ITFSYMNUM;
typedef struct ITFTRYREC ITFTRYREC;
typedef struct ITFTUPNODE ITFTUPNODE;
typedef struct KEPTNODE KEPTNODE;
typedef struct KILLACT KILLACT;
typedef struct LABELOFFSETLIST LABELOFFSETLIST;
typedef struct LGOLIST LGOLIST;
typedef struct LIFETIME LIFETIME;
typedef struct LIFUNCTABLE LIFUNCTABLE;
typedef struct LILINE LILINE;
typedef struct LINEREC LINEREC;
typedef struct LINRUN LINRUN;
typedef struct LIROW LIROW;
typedef struct LISRC LISRC;
typedef struct LIST LIST;
typedef struct LISTNODE LISTNODE;
typedef struct LIVERANGE LIVERANGE;
typedef struct LOCAL_REC LOCAL_REC;
typedef struct LOCBLK LOCBLK;
typedef struct LOCSYMNODE LOCSYMNODE;
typedef struct LUR LUR;
typedef struct LURINV LURINV;
typedef struct LURMOVE LURMOVE;
typedef struct LURRED LURRED;
typedef struct LURTUP LURTUP;
typedef struct LiveInstance LiveInstance;
typedef struct MBALLO MBALLO;
typedef struct MBALLOMAP MBALLOMAP;
typedef struct MDINIT MDINIT;
typedef struct MDTYPEENT MDTYPEENT;
typedef struct METAINFO METAINFO;
typedef struct MGDFIELD MGDFIELD;
typedef struct MODEMIT MODEMIT;
typedef struct MSGENT MSGENT;
typedef struct MemoryAllocationBlock MemoryAllocationBlock;
typedef struct ModFileHash ModFileHash;
typedef struct NAMEENT NAMEENT;
typedef struct NAMENODE NAMENODE;
typedef struct NODE NODE;
typedef struct OBJFOBJ OBJFOBJ;
typedef struct OBJMAPLIST OBJMAPLIST;
typedef struct OMPHELPERINFO OMPHELPERINFO;
typedef struct OMPSECTION OMPSECTION;
typedef struct OOGRAPH OOGRAPH;
typedef struct OOHASH OOHASH;
typedef struct OONODE OONODE;
typedef struct OOSCOPE OOSCOPE;
typedef struct OPTRENAME OPTRENAME;
typedef struct OPVECT OPVECT;
typedef struct ORDERNODE ORDERNODE;
typedef struct OUTLINEREC OUTLINEREC;
typedef struct OVERLAY OVERLAY;
typedef struct Operand Operand;
typedef struct PARAMCMP PARAMCMP;
typedef struct PARAMMEMO PARAMMEMO;
typedef struct PASIDXNODE PASIDXNODE;
typedef struct PASITER PASITER;
typedef struct PASVALUE PASVALUE;
typedef struct PCHFILE PCHFILE;
typedef struct PCHFILELIST PCHFILELIST;
typedef struct PCHMAP PCHMAP;
typedef struct PCHMAPENT PCHMAPENT;
typedef struct PEQINDIR PEQINDIR;
typedef struct PGARCREF PGARCREF;
typedef struct PGCASE PGCASE;
typedef struct PGDARCREC PGDARCREC;
typedef struct PGDCALLEE PGDCALLEE;
typedef struct PGDCASEREC PGDCASEREC;
typedef struct PGDCGNODE PGDCGNODE;
typedef struct PGDFGREC PGDFGREC;
typedef struct PGDPARTIALINLINEESRECORD PGDPARTIALINLINEESRECORD;
typedef struct PGDSAV PGDSAV;
typedef struct PGEDGE PGEDGE;
typedef struct PGHIST PGHIST;
typedef struct PGINFO PGINFO;
typedef struct PGN PGN;
typedef struct PGOCOUNTS PGOCOUNTS;
typedef struct PGSITE PGSITE;
typedef struct PGUENT PGUENT;
typedef struct POGOBR POGOBR;
typedef struct POGOCOMP POGOCOMP;
typedef struct POOLCHUNK POOLCHUNK;
typedef struct PRAGATTR PRAGATTR;
typedef struct PRAGNODE PRAGNODE;
typedef struct PROBEINFO PROBEINFO;
typedef struct PROBELNODE PROBELNODE;
typedef struct PROC_REC PROC_REC;
typedef struct PTERM PTERM;
typedef struct PTERMINDEP PTERMINDEP;
typedef struct PTINLBU PTINLBU;
typedef struct PTINLSSRLIST PTINLSSRLIST;
typedef struct QUEUE_U32 QUEUE_U32;
typedef struct RECYC RECYC;
typedef struct REGATTR REGATTR;
typedef struct RELARR16 RELARR16;
typedef struct RELARR64 RELARR64;
typedef struct RELOC RELOC;
typedef struct RELOCNODE RELOCNODE;
typedef struct RETADDR RETADDR;
typedef struct RETSTUB RETSTUB;
typedef struct RTCFRAMEDESC RTCFRAMEDESC;
typedef struct RTCUNINIT RTCUNINIT;
typedef struct RVAMapStruct RVAMapStruct;
typedef struct SB1K SB1K;
typedef struct SB256 SB256;
typedef struct SBVITER32 SBVITER32;
typedef struct SCCNODE SCCNODE;
typedef struct SCHOPINFO SCHOPINFO;
typedef struct SCHUNIT SCHUNIT;
typedef struct SCOPEMAP SCOPEMAP;
typedef struct SCOPENODE SCOPENODE;
typedef struct SDUTMP SDUTMP;
typedef struct SECTNODE SECTNODE;
typedef struct SEGLIST SEGLIST;
typedef struct SEGNODE SEGNODE;
typedef struct SEHCALLS SEHCALLS;
typedef struct SEHINFO SEHINFO;
typedef struct SETCCPAT SETCCPAT;
typedef struct SHRINKLOC SHRINKLOC;
typedef struct SHRUNKREGSTRUCT SHRUNKREGSTRUCT;
typedef struct SIGBUF SIGBUF;
typedef struct SORTED_LR SORTED_LR;
typedef struct SRREF SRREF;
typedef struct SSABLKLIST SSABLKLIST;
typedef struct SSAHSHNODE SSAHSHNODE;
typedef struct SSATUPLIST SSATUPLIST;
typedef struct SSAUSE SSAUSE;
typedef struct SSAUSENODE SSAUSENODE;
typedef struct SSAUSEVEC SSAUSEVEC;
typedef struct SSESYMUSE SSESYMUSE;
typedef struct SSRINIT SSRINIT;
typedef struct SSRLISTNODE SSRLISTNODE;
typedef struct SSRLNODE SSRLNODE;
typedef struct SSRMAP SSRMAP;
typedef struct SSRREFN SSRREFN;
typedef struct SSRREFS SSRREFS;
typedef struct SSRTREELIST SSRTREELIST;
typedef struct STATENODE STATENODE;
typedef struct STKOVERLAY STKOVERLAY;
typedef struct STNODE STNODE;
typedef struct STRTAB STRTAB;
typedef struct STRTAB0 STRTAB0;
typedef struct SYMLINK SYMLINK;
typedef struct SYMLISTNODE SYMLISTNODE;
typedef struct SYMPAIR SYMPAIR;
typedef struct SYMROW SYMROW;
typedef struct SYMVINFO SYMVINFO;
typedef struct SYMWALKDATA SYMWALKDATA;
typedef struct SZPVP SZPVP;
typedef struct SymSet SymSet;
typedef struct SymSetIterator SymSetIterator;
typedef struct TARGETFIXUPLIST TARGETFIXUPLIST;
typedef struct TCF TCF;
typedef struct TEMPLIST TEMPLIST;
typedef struct TINTRIN2 TINTRIN2;
typedef struct TKHASHNODE TKHASHNODE;
typedef struct TOKREC TOKREC;
typedef struct TRYNODE TRYNODE;
typedef struct TRYREC TRYREC;
typedef struct TRYSTK TRYSTK;
typedef struct TUPLIST TUPLIST;
typedef struct TUPPAIR TUPPAIR;
typedef struct TUPROW TUPROW;
typedef struct TUPSTACK TUPSTACK;
typedef struct UNDOINFO UNDOINFO;
typedef struct VALUEINFO VALUEINFO;
typedef struct VIRTSECT VIRTSECT;
typedef struct VSPARENT VSPARENT;
typedef struct VTENT VTENT;
typedef struct WARNENT WARNENT;
typedef struct WGEXITARC WGEXITARC;
typedef struct WGEXITS WGEXITS;
typedef struct WPACALLREC WPACALLREC;
typedef struct WPACG WPACG;
typedef struct WPACONSTINFO WPACONSTINFO;
typedef struct WPAFORMALREC WPAFORMALREC;
typedef struct WPARANGEDESC WPARANGEDESC;
typedef struct WPARANGEENTRY WPARANGEENTRY;
typedef struct WPARANGEPARAMINFO WPARANGEPARAMINFO;
typedef struct WPASUM WPASUM;
typedef struct WPASUMMARY WPASUMMARY;
typedef struct WPASYM WPASYM;
typedef struct WRNPOOL WRNPOOL;
typedef struct WRNSYMLIST WRNSYMLIST;
typedef struct WVMEH WVMEH;
typedef struct WVMFUNCFLAGSSTATE WVMFUNCFLAGSSTATE;
typedef struct WVMLIFE WVMLIFE;
typedef struct WVMNODE WVMNODE;
typedef struct WVMOVERLAY WVMOVERLAY;
typedef struct WVMREFENT WVMREFENT;
typedef struct WVMRPBLK WVMRPBLK;
typedef struct WVMSHORTMAP WVMSHORTMAP;
typedef struct WVMSHORTPAIR WVMSHORTPAIR;
typedef struct WVMSIGCACHE WVMSIGCACHE;
typedef struct WVMSIGHASH WVMSIGHASH;
typedef struct WVMTOKENENT WVMTOKENENT;
typedef struct WVMUNDOINFO WVMUNDOINFO;
typedef struct XMMCHAINSTK XMMCHAINSTK;
typedef struct XNODE XNODE;
#ifndef _WINDOWS_   // windows.h (included before c2.h) defines GUID
typedef struct _GUID GUID;
#endif
typedef struct _cpinfo _cpinfo;
typedef struct force_action force_action;
typedef struct initil initil;
typedef struct msnode msnode;
typedef struct smag smag;
typedef struct tagASSEMBLYLIST ASSEMBLYLIST;
typedef struct tagASSEMBLYMETADATA ASSEMBLYMETADATA;
typedef struct tagCILMETASCOPE CILMETASCOPE;
typedef struct tagCOMEHCLAUSE COMEHCLAUSE;
typedef struct tagCOMEHMARK COMEHMARK;
typedef struct tagCORSIGBUILDER CORSIGBUILDER;
typedef struct tagCSTREAM CSTREAM;
typedef struct tagDIFFSIZE tagDIFFSIZE;
typedef struct tagFGDAGGRAPH FGDAGGRAPH;
typedef struct tagFILEMAPLIST tagFILEMAPLIST;
typedef struct tagILDECODER ILDECODER;
typedef struct tagILPDB tagILPDB;
typedef struct tagIMPNODE IMPNODE;
typedef struct tagOBJMAPLIST tagOBJMAPLIST;
typedef struct tagPOGOSESEREGION tagPOGOSESEREGION;
typedef struct tagPSBP_RANGE tagPSBP_RANGE;
typedef struct tagPSBP_REWRITE tagPSBP_REWRITE;
typedef struct tagPSBP_WORKLIST tagPSBP_WORKLIST;
typedef struct tagSEHINFO tagSEHINFO;
typedef struct tagTRACE tagTRACE;
typedef struct tagTRACEBLOCK tagTRACEBLOCK;
typedef struct tagX87STK X87STK;
typedef struct umag umag;
typedef struct FESYM FESYM;
typedef struct INITNODE INITNODE;
typedef struct tagSYMTAB SYMTAB;
typedef struct SSR SEGSSR;
typedef struct tagMOD tagMOD;
typedef struct PARAMCMPLIST PARAMCMPLIST;
typedef struct TCFREC TCFREC;
typedef struct TERM TERM;
typedef struct CALLSITE CALLSITE;
typedef struct PGDREC PGDREC;
typedef struct PGDFUNC PGDFUNC;
typedef struct PGDS PGDS;
typedef struct POGODATASET POGODATASET;
typedef struct tagPOGOVALUEPROBE POGOVALUEPROBE;
typedef struct tagPROBEINFO PROBEINFO_V;
typedef struct FunctionSymbols FunctionSymbols;

// ---- definitions (dependency order)
// interf
struct AGGRPAS {
    struct AGGRPAS* next;   // 0x00 [C]
    unsigned pas;           // 0x04 the aggregate PAS index [C]
    SBV*   members;         // 0x08 PAS indexes it stands for (ItfFuncInterf2 ORs them in) [C]
    u32    fc;
    u8     flags;           // 0x10 bit 0 / bit 1: conservative for writes / reads [C use, I meaning]
};
// misc
struct ALLOTEMP { struct ALLOTEMP* next; int key; SSR* ssr; };
// inline
struct ARGLINK { struct ARGLINK* next; TUPLE* t; };
// inline
struct ARGMAP {             // struct tagARGMAP node, built by BuildArgMap, one per formal
    struct ARGMAP* next;            // 0x00
    TUPLE* actual;                  // 0x04 the actual argument's OPARG/OPMBARG leaf
    TUPLE* formal;                  // 0x08
    TUPLE* repl;                    // 0x0c leaf that replaces the formal (0 = none)
    u32    f10;
    u32    flags;                   // 0x14 [I]
    u32    f18;
};
// dbg
struct GBUF { u8* ptr; u32 len; u32 cap; u8 owned; u8 pad[3]; };
// dbg
struct ARR4K { GBUF b; u8 inl[0x1000]; u32 count; };
// optdbg
struct DFSENT { u32 id; u32 next; };
// optdbg
DEF_ARRAY(ARR_DFS_64, DFSENT, 64);
// optdbg
struct Operand { u32 id; u32 f4; };
// optdbg
DEF_ARRAY(ARR_OPERAND_64, Operand, 64);
// optdbg
DEF_ARRAY(ARR_PCB_16, struct CControlBlock*, 16);
// optdbg
DEF_ARRAY(ARR_PCB_64, struct CControlBlock*, 64);
// optdbg
DEF_ARRAY(ARR_U32_16, u32, 16);
// optdbg
DEF_ARRAY(ARR_U32_256, u32, 256);
// optdbg
DEF_ARRAY(ARR_U32_64, u32, 64);
// optdbg
DEF_ARRAY(ARR_U8_4096, u8, 4096);
// interf
struct ASMINFO {
    ASMINFO* next;          // 0x00 [C]
    PASNODE* defs;          // 0x04 what it may write: dst syms, callees' known globals (BuildTupleListPointsAtSets,
                            //      AdjustAsmInfoForCall; part f) [C]
    PASNODE* pas;           // 0x08 what it may touch (BuildTupleListPointsAtSets fills it) [C]
    u32    f0c;             // 0x0c PAS index of defs (0 = none; ComputePointsAtSets builds its set) [C]
    unsigned pasIndex;      // 0x10 its PAS index (NextPasIndex++) [C]
    SYM*   scopeSym;        // 0x14 SCOPESTACK[i].f4 of the scope it is in [C]
    u32    flags;           // 0x18 bit 0: calls something unknown (AdjustAsmInfoForCall; part f) [C]
};
// coff
typedef SSR SYMBOL;
// coff
struct ASSOCNODE { struct ASSOCNODE* next; SYMBOL* seg; SYMBOL* comdat; };
// pogoinline
struct BENEFITNODE {        // getmem(7, 0x10): sorted list of the call sites of one node (ProcessCallSite)
    CGSITE* site; struct BENEFITNODE* next; i64 benefit;
};
// wpatd
struct BESYMLIST { struct BESYMLIST* next; SYM* sym; };
// optdbg
struct BITSET { GBUF b; u32 inl[256]; u32 nwords; };
// mdmiscw
struct BKTARGET { struct BKTARGET* next; TUPLE* label; };
// lglobmd
struct BLKINFO {                        // per-block hi-zero record (lglobopt.c)
    unsigned in; unsigned out; int evaluated; int f0c; int f10; LGOLIST* cvts;
};
// outline
struct BLKNEST {
    struct BLKNEST* next;       // 0x00 next sibling
    struct BLKNEST* child;      // 0x04 first child
    struct BLKNEST* lastChild;  // 0x08
    struct BLKNEST* parent;     // 0x0c
    union { TUPLE* begin; TUPLE* start; };  // 0x10 OPBLKSTART tuple [start: omp]
    TUPLE* end;                 // 0x14 OPBLKEND tuple
    int   id;                   // 0x18 nesting counter at the block (also written into the scope byte of its symbols)
    void* lineBegin;            // 0x1c line record at the block's start
    void* lineEnd;              // 0x20 ... and at its end
    u8    hasEh;                // 0x24 the block is preceded by a try/EH instruction (OPSEHTRY/OPEHTRY)
    u8    pad[3];
};
// pogoinline
struct BLOCKLIST { BLOCK* block; struct BLOCKLIST* next; union { int f08; unsigned callNum; /* interf: call number after the block's last call */ }; };
// loop
struct BLOCKSTACK { BLOCK* block; struct BLOCKSTACK* next; };
// bp
typedef int (__fastcall *BPHEURFN)(BLOCK* b, BLOCK* s1, BLOCK* s2);
// cgintrin
typedef unsigned long long u64;
// bp
struct BPHEUR {
    double   prob;          // 0x00 hit rate of the heuristic
    BPHEURFN fn;            // 0x08
    int      pad0c;
    u64      mask;          // 0x10 bit in the block's applied-heuristics mask
    const char* name;       // 0x18 "LBH", "RCH", ...
    int      pad1c;
};
// misc
struct BTNODE { struct BTNODE* next; unsigned* node; unsigned pos; };
// misc
struct BTREE {      // btree of 32-bit keys, 4-byte values [il.h]; 0x34 bytes: offsets from BtreeCreate/BtreeAdd (disasm)
    unsigned* root;                 // 0x00
    BTNODE* stack;                  // 0x04
    BTNODE* freeNodes;              // 0x08
    unsigned level;                 // 0x0c
    union { unsigned maxKey; unsigned nextKey; };   // 0x10 one past the largest key added (coffemit hands out keys from it)
    union { unsigned shift; unsigned count_hi; };   // 0x14 count_hi: misc.c's old name (BtreeCreate's 0 is the shift)
    unsigned height;                // 0x18
    unsigned innerSize;             // 0x1c 1 << innerBits
    unsigned leafSize;              // 0x20 1 << leafBits
    union { int innerBits; unsigned bits24; };      // 0x24
    union { int leafBits; unsigned bits28; };       // 0x28
    unsigned count;                 // 0x2c entries added
    int heap;                       // 0x30 getmem heap (9)
};
IL_CHK(BTREE, sizeof(struct BTREE) == 0x34);
// p2symtab
struct CALLEE { struct CALLEE* next; u32 key; u16 cnt; };
// pogo
struct CALLSITE {                   // per-function profile data, getmem(0, 0x40)
    int id; SSR_FUNC* func; i64 count; CALLSITE* parent; void* path; POGOBR** table; i64* counts; unsigned* ids;
    int probes; int vprobes; int f2c; unsigned short n30; unsigned short n32; unsigned short tabsize; unsigned short pad36; int flags;
};
// inline
struct CAND {
    struct CAND* next;              // 0x00
    TUPLE* call;                    // 0x04 the call tuple
    u32    depth;                   // 0x08 low byte = inline depth limit (#pragma inline_depth, 0xff = none)
    u32    f0c;
    u32    wlo, whi;                // 0x10 block weight (64 bit; 1e8 = straight-line)
    u8     f18, regPres;            // 0x19 caller register pressure at the call (wvm)
    u8     f1a, f1b;
    u32    flags;                   // 0x1c bit0 ?, bit1 ?, bit2 call in a loop, bit3 ?, bit4 pogo
};
// inline
struct CANDS {              // struct tagCANDIDATES (head record returned by GetInlineCandidates)
    CAND* first;
};
// utccom
struct CC2 {                // the one object c2 hands the linker; interfaces at +0x10..+0x1c  [utccom.h]
    unsigned long module;           // 0x00 result of LtcgProcessIlObj / MSIlExe (the "file" handle); cleared by CodeGen
    struct CCOFF* coff;             // 0x04 made in XObjHandler2::Init, deleted by ~CC2
    void* objfile2;                 // 0x08 cached IObjFile2 interface (IObjFileForFile)
    long refs;                      // 0x0c
    const void* vt[4];              // 0x10 XObjFile2, 0x14 XObjHandler2, 0x18 XEnumPublics, 0x1c XCOFFObj
};
// utccom
struct CCOFF {              // 0x18: refs first, then five interfaces [utccom.h]
    long refs;                      // 0x00
    const void* vt[5];              // 0x04 XEnumContrib, 0x08 XEnumCOFFSymRO, 0x0c XEnumCOFFSymRW, 0x10 XCOFFSymTabRO, 0x14 XCOFFSymTabRW
};
// utccom
struct CCOFFAuxSym {        // 0x0c [utccom.h]
    void* aux;                      // 0x00 aux record holder (+4 isection, +0xc payload)
    long refs;                      // 0x04
    const void* vt;                 // 0x08 XCOFFAuxSym
};
// utccom
struct CCOFFSym {           // 0x1c [utccom.h]
    void* sym;                      // 0x00 COFF symbol record; first dword = kind 1/2/other
    unsigned long isym;             // 0x04 symbol index
    long mode;                      // 0x08 1 = read-only view, 2 = read-write view
    long refs;                      // 0x0c
    const void* vt[3];              // 0x10 XEnumAuxSym, 0x14 XCOFFSymRO, 0x18 XCOFFSymRW
};
// optdbg
struct DEFPAIR { u32 key; TUPLE* tuple; u32 aux; };
// optdbg
struct DEFROW { u32 state; DEFPAIR p; };
// optdbg
struct HA_DEF { GBUF b; DEFROW inl[16]; u32 nrows; u32 used; };
// optdbg
struct SymSet {
    BITSET bits;        // 0x000
    ARR_U32_64 ids;     // 0x414 ids in the order added; count at 0x524
    u32 nvalid;         // 0x528 how many of them are still in the bits
    u8 clean;           // 0x52c
    u8 pad[3];
};
// optdbg
struct CControlBlock {
    u32 id;                 // 0x000 index in the graph
    TUPLE* first;           // 0x004 the block's TK_BLOCK tuple: the backward walk stops here (exclusive)
    TUPLE* last;            // 0x008 its last tuple: the backward walk starts here
    u8 pad0c[8];
    ARR_PCB_64 preds;       // 0x014
    ARR_PCB_64 succs;       // 0x128
    SymSet use;             // 0x23c upward-exposed uses [I]
    SymSet kill;            // 0x76c defs not preceded by a use [I]
    SymSet liveOut;         // 0xc9c
    SymSet liveIn;          // 0x11cc
    ISymIdCallback* cb;     // 0x16fc
    SymSet reach;           // 0x1700 definitions made here that still have to be matched to a predecessor [I]
    HA_DEF outDefs;         // 0x1c30 definition (symbol key -> defining tuple) that leave the block
    HA_DEF inDefs;          // 0x1d48 definitions that reach the block's entry
};
// optdbg
struct INSTRPAIR { TUPLE* key; SYMBOL* sym; u32 off; };
// optdbg
struct INSTRROW { u32 state; INSTRPAIR p; };
// optdbg
struct HA_INSTR { GBUF b; INSTRROW inl[1024]; u32 nrows; u32 used; };
// optdbg
struct CControlGraph {
    FUNC* func;             // 0x0000
    ARR_PCB_16 blocks;      // 0x0004 FixedSizeArray<CControlBlock*,16> (grown to the block count)
    HA_INSTR instrs;        // 0x0058 tuple -> (symbol, byte offset in it)
    ISymIdCallback* cb;     // 0x4070
};
// optdbg
struct CSymIdCallbackDefault { const struct ISymIdCallbackVtbl* vt; ARR_OPERAND_64 scratch; };
// optdbg
struct FSA_TUP4096 { GBUF b; TUPLE* inl[4096]; u32 count; };
// optdbg
struct SYMPAIR { u32 key; struct CDbgSymbol* sym; };
// optdbg
struct SYMROW { u32 state; SYMPAIR p; };
// optdbg
struct HA_SYM { GBUF b; SYMROW inl[256]; u32 nrows; u32 used; };
// optdbg
struct STRTAB0 { GBUF chars; u8 cinl[0x1000]; u32 charsSize; ARR_U32_256 idx; };
// optdbg
struct CDbgInfoGenerator {
    const struct ILivenessCallbackVtbl* vt;     // 0x0000
    FUNC* func;             // 0x0004
    DBGSYMS* out;           // 0x0008 the DebugSOptimizedCodeSymbols being filled
    CControlGraph graph;    // 0x000c
    STRTAB0 strtab;         // 0x4080 (unused here beyond construction)
    HA_SYM syms;            // 0x54a8 symbol key -> CDbgSymbol*
    SymSet curLive;         // 0x60c0 the symbols live at the instruction being walked
    FSA_TUP4096 lastUse;    // 0x65f0 symbol key -> the tuple it was last seen at (walking backwards)
    CSymIdCallbackDefault defcb;    // 0xa604
};
// optdbg
struct LiveInstance { SYMBOL* sym; u32 strId; u32 start; u32 end; };
// optdbg
struct LIROW { u32 state; LiveInstance v; };
// optdbg
struct HA_LI { GBUF b; LIROW inl[64]; u32 nrows; u32 used; };
// optdbg
DEF_ARRAY(STR256, char, 256);
// optdbg
struct CDbgSymbol {
    u32 symid;              // 0x000
    STR256 name;            // 0x004
    u32 type;               // 0x118 CodeView type
    u16 flags;              // 0x11c CV_LVARFLAGS (bit 3: has a child [I])
    u16 pad11e;
    struct CDbgSymbol* parent;  // 0x120
    u32 offset;             // 0x124 offset in the parent
    HA_LI live;             // 0x128 live instances, merged as they widen
    ARR_U32_256 children;   // 0x640 Array<CDbgSymbol*,256>: the symbols that name a member of this one
};
// utccom
struct CEnumExternalFilenames {   // 0x1c [utccom.h]
    unsigned short* buf;            // 0x00 double-NUL string list: {enum dword, wide string} pairs
    int f04;
    int len;                        // 0x08 in wide chars
    int pos;                        // 0x0c
    long refs;                      // 0x10
    const void* vt[2];              // 0x14 XEnumExternalFilenames, 0x18 XEnumExternalFilenames2
};
// cg
#pragma pack(push, 1)
struct CGCALLEE {       // CGNODE.callees (0x0c) and CGNODE.virtCallees (0x4c) elements: 0xd bytes
    struct CGCALLEE* next;      // 0x00
    struct CGNODE* node;        // 0x04 the callee's node
    CGCALLSITE* sites;          // 0x08 one record per call site (count each)
    u8 flags;                   // 0x0c bit 0 recursive arc (CgIdentifyNodeRecursion)
};
#pragma pack(pop)
// cg
#pragma pack(push, 1)
struct CGCALLER { struct CGCALLER* next; struct CGNODE* node; };
#pragma pack(pop)
// cg
#pragma pack(push, 1)
struct CGCALLSITE { struct CGCALLSITE* next; int f4, f8; u16 count; };
#pragma pack(pop)
// cg
struct CGCSTACK { CGCALLEE** v; int top; int cap; };
// pogo
struct CGEDGE { struct CGEDGE* next; CGNODE* node; CGSITE* sites; };
// cg: the weighted graph CgDoubleAlignInit builds, getmem(0x11, 0x19), one per callee arc. cg.obj's own name for it
// is CGEDGE (CgGetCallerEdge...), but the other modules' "CGEDGE" is the CGNODE.callees list element (CGCALLEE).
typedef struct CGWEDGE CGWEDGE;
#pragma pack(push, 1)
struct CGWEDGE {
    struct CGNODE* caller;      // 0x00
    struct CGNODE* callee;      // 0x04
    unsigned weight;            // 0x08 call count (CgAnnotateEdgeWeight adds 5^loopdepth)
    int id;                     // 0x0c
    struct CGWEDGE* nextIn;     // 0x10 next edge in the callee's incoming list (CGINFO.in)
    struct CGWEDGE* nextOut;    // 0x14 next edge in the caller's outgoing list (CGINFO.out)
    u8 flags;                   // 0x18 1 hoisted, 2 recursive arc, 4 settled
};
#pragma pack(pop)
// cg
#pragma pack(push, 1)
struct CGINFO {
    int local;                  // 0x00 alignment-need weight of the function itself (CgDoubleAlignCollectInfo)
    int accum;                  // 0x04 accumulated weight (CgComputeAccumWeight)
    int callWeight;             // 0x08
    CGWEDGE* in;                // 0x0c incoming edges (CgGetCallerEdge)
    CGWEDGE* out;               // 0x10 outgoing edges (CgGetCalleeEdge)
    u8 flags;                   // 0x14 1 self-recursive, 2 recursive, 4 decided
};
#pragma pack(pop)
// pogoinline
struct CGSITE {             // call site on one callee edge
    struct CGSITE* next;            // 0x00
    union {
    int f04;                        // 0x04 CALLARGS*: {int fixedCost; int n; {short param, short callee param} args[n]; ...}
    int id;                         // 0x04 pogo: call site id matched against CALLSITE+0x10
    };
    union {
    unsigned key;                   // 0x08 inline-path key; -1 = pruned (PruneCallSites)
    int count;                      // 0x08 pogo: path value offset added to CALLSITE+0x14
    };
    unsigned short num;             // 0x0c call site number (1 based, index into PGINFO.callees + 1)
    unsigned short pad0e;
};
// wpatd
struct CGWPA58 { u8 f00[0xc]; int f0c; u8 f10[8]; i64 f18; };
// cinfo
struct CIINFO {                 // SSR_FUNC+0x4c -> getmem'd per-function entry info
    struct SSR_FUNC* nativeEntry;       // 0x00 the native entry symbol made by CiCreateNativeEntrySymbol
    SSR* dataSym;                       // 0x04 the "__unep@" data symbol (CiEmitManagedToNativeEntryAddrData)
    int   f08;
    void* seg;                          // 0x0c (non-zero after the unmanaged entry has a segment)
    int   f10;
};
// utccom
struct CLinkData {          // 0x1c [utccom.h]
    unsigned char* data;            // 0x00
    unsigned long size;             // 0x04
    int owned;                      // 0x08 data is p2malloc'd and freed with the object
    int mode;                       // 0x0c 1 = ILinkDataRO, 2 = ILinkDataRW
    long refs;                      // 0x10
    const void* vt[2];              // 0x14 XLinkDataRO, 0x18 XLinkDataRW
};
// utccom
struct CLinkError {         // 0x2c in a 0x30 allocation [utccom.h]
    int errType;                    // 0x00
    int f04;
    unsigned long long objtk1;      // 0x08
    unsigned long long objtk2;      // 0x10
    unsigned short* sz;             // 0x18 BSTR
    unsigned long dwInfo;           // 0x1c
    int valid;                      // 0x20
    long refs;                      // 0x24
    const void* vt;                 // 0x28 XLinkError2
};
// coffemit
#pragma pack(push, 1)
struct COFF_AUX {           // section aux symbol (0x12; 0x14 for bigobj) [il.h]
    u32 length; u16 nreloc, nline; u32 checksum; u16 number; u8 selection; u8 pad; u16 numberHi;
};
#pragma pack(pop)
// coffemit
#pragma pack(push, 1)
struct COFF_BIGHDR {        // ANON_OBJECT_HEADER_BIGOBJ, 0x38 bytes [il.h]
    u16 sig1, sig2, version, machine; u32 time; u32 classid[4]; u32 sizeOfData, flags, metaSize, metaOff;
    u32 nsections, symptr, nsyms;
};
#pragma pack(pop)
// coffemit
struct COFF_BUF { struct COFF_BUF* next; u8 data[500]; };
// coffemit
#pragma pack(push, 1)
struct COFF_FILEHDR {       // IMAGE_FILE_HEADER, 0x14 bytes [il.h]
    u16 machine, nsections; u32 time, symptr, nsyms; u16 optsize, chars;
};
#pragma pack(pop)
// coff
struct COFF_INIT {
    unsigned short version;         // 0x00 1
    unsigned short machine;         // 0x02 0x14c (i386); 0xc13 under the CIL-to-obj pass
    union { int f04; unsigned memThreshold; };          // 0x04 -1 (coffemit: memory threshold)
    union { wchar_t* modname; void* filename; };        // 0x08 copy of _Modulename
    union { FILE* obj; FILE* file; };                   // 0x0c _Obj
    union {
        void* (__fastcall* memallo)(unsigned);          // 0x10 coff_memallo
        void* (__fastcall* memHandler)(int size);       //      coffemit's view
    };
    union {
        void (__fastcall* fatal)(int, unsigned short* const, int);      // 0x14 coff_fatal
        void (__fastcall* errHandler)(int code, const wchar_t* file, int line);
    };
    union {
        unsigned long (__fastcall* gettime)(void);      // 0x18 coff_gettime
        unsigned (__cdecl* timeHandler)(void);          //      coffemit's view (no arguments: same call)
    };
    union { unsigned stamp; unsigned featValue; };      // 0x1c compiler id << 16 | 0xc627 (@comp.id value, 0 = none)
    union { unsigned char ltcgmeta; char attrib; };     // 0x20 module wants managed metadata
    char pad[3];
};
// coffemit
struct COFF_PHYSSECT {      // tagCOFF_PHYSSECT, 0x3c bytes: one contribution of a virtual section [il.h]
    struct COFF_PHYSSECT* next;     // 0x00 circular list of the virtual section
    struct COFF_VIRTSECT* virt;     // 0x04
    union { u32 symidx; unsigned characteristics; };  // 0x08 index of its section symbol; coff ORs IMAGE_SCN_ALIGN bits here (coff_closesection)
    IFILE* ifile;                   // 0x0c
    struct COFF_RELOCCHUNK* relocs; // 0x10 last chunk of the relocation list (circular)
    u32 size;                       // 0x14
    u32 f18, f1c;                   // 0x18 0x1c written 0
    u32 rawptr;                     // 0x20 file offset of the raw data
    u32 relocptr;                   // 0x24 file offset of the relocations
    u32 index;                      // 0x28 section number
    u16 flags;                      // 0x2c bit0 flushed
    u16 pad2e;
    union { u32 nrelocs; u32 nreloc; };  // 0x30
    u32 stiIdx;                     // 0x34 string index of a long section name
    u32 f38;
};
// coffemit
#pragma pack(push, 1)
struct COFF_RELOC {         // IMAGE_RELOCATION, 10 bytes [il.h]
    u32 addr;                       // 0x00 VirtualAddress
    u32 symidx;                     // 0x04 SymbolTableIndex
    u16 type;                       // 0x08
};
#pragma pack(pop)
// coffemit
struct COFF_RELOCCHUNK { u32 count, cap; struct COFF_RELOCCHUNK* next; COFF_RELOC r[1]; };
// coffemit
#pragma pack(push, 1)
struct COFF_SECHDR {        // IMAGE_SECTION_HEADER, 0x28 bytes [il.h]
    char name[8]; u32 vsize, vaddr, rawsize, rawptr, relocptr, lineptr; u16 nreloc, nline; u32 chars;
};
#pragma pack(pop)
// coffemit
struct COFF_STI { char* str; u16 len; u8 flags; u8 pad; };
// coffemit
struct COFF_SYM {           // tagCOFF_SYM, 0x10 bytes: symbol table slot [il.h]
    u32 kind;                       // 0x00 1 .file, 2 section, 3 symbol, 5 aux, 6 aux placeholder (EnC)
    u32 sec;                        // 0x04 section number (-1 absolute, 0 undefined)
    void* sym;                      // 0x08 front-end SYMBOL (kind 2: for the section symbol)
    void* payload;                  // 0x0c COFF_SYM16 (kind 3, 5), COFF_PHYSSECT (kind 2), file record (kind 1)
};
// coffemit
#pragma pack(push, 1)
struct COFF_SYM16 {         // IMAGE_SYMBOL, 0x12 bytes [il.h]
    u32 name0, name1;               // 0x00 short name, or name0 == 0 and name1 = string index (then a string-table offset)
    u32 value;                      // 0x08
    u16 sec;                        // 0x0c section number
    u16 type;                       // 0x0e
    u8  sc;                         // 0x10 storage class
    u8  naux;                       // 0x11
};
#pragma pack(pop)
// coffemit
#pragma pack(push, 1)
struct COFF_SYM20 {         // IMAGE_SYMBOL_EX (bigobj), 0x14 bytes [il.h]
    u32 name0, name1;
    u32 value;
    u32 sec;
    u16 type;
    u8  sc;
    u8  naux;
};
#pragma pack(pop)
// coffemit
struct COFF_TMPREC { u32 offset; u32 size; };
// coff
struct COFF_VIRTSECT {      // _CurrentVirtSect 0x10d0d644; tagCOFF_VIRTSECT, 0x24 bytes (coffemit HMEM(0x24))
    union { COFF_PHYSSECT* phys; COFF_PHYSSECT* last; };   // 0x00 last contribution (coffemit)
    union { unsigned f04; char* name; };    // 0x04
    union { unsigned f08; u32 chars; };     // 0x08 section characteristics (0x1000 comdat, 0x200 info, ...)
    union { unsigned base; u32 offset; };   // 0x0c bytes in the contributions before the last one
    union { unsigned f10; u32 id; };        // 0x10 key in VirtSectTab
    union {
        unsigned char flags;        // 0x14 bit 1: has data in this file
        u16 flags16;                // 0x14 coffemit (word ops): 1 has contributions, 2 open, 4 skipped by CoffTerm, 8 created
    };
    u8 selection;                   // 0x16 comdat selection (coffemit)
    unsigned char pad17;
    u32 assoc;                      // 0x18 associated section (coffemit)
    union { unsigned sig1c; u32 checksum; };   // 0x1c running section signature (SigForPbCb) of .drectve text
    union { unsigned sig20; u32 f20; };        // 0x20 running signature of the entry names (coff_entry)
};
IL_CHK(COFF_VIRTSECT, sizeof(struct COFF_VIRTSECT) == 0x24);
// stack
struct COLOR {                                 // 0x1c bytes; array _Colort (getmem(7, n * 0x1c))
    SBV* elems;             // 0x00 elements (symNumToSym indexes) in this colour
    SBV* live;              // 0x04 union of their bvLiveOnDef sets
    int  size;              // 0x08 bytes (4-aligned for the total)
    int  weight;            // 0x0c summed reference counts
    int  offset;            // 0x10 parameters: the SSR offset
    int  align;             // 0x14
    u8   gslevel;           // 0x18 StkGSBufferLevel (0 = none; sorts first)
    u8   pad19[3];
};
// msil
struct COMEHMARKER { int offset; TUPLE* t; unsigned token; };
// imeta
typedef long (__stdcall *COMFN)();
// utccom
struct COMGUID { unsigned long d1; unsigned short d2, d3; unsigned char d4[8]; };
// imeta
struct COMLINEINFO { unsigned short* file; unsigned char* chksum; int offset; int line; };  // 0x10; offset 0x8, line 0xc: IMetaExtractDebugInfo stores, MSILBytesToTuples reads (disasm)
// coff
struct COMMENT { struct COMMENT* next; union { int kind; int type; }; char* text; };
// dnutils
struct COMOBJ { void** vt; };
// pogolayout
struct COMPARC {
    POGOCOMP* a;            // 0x00 (the free list links through this field)
    POGOCOMP* b;            // 0x04
    __int64 weight;         // 0x08
    struct COMPARC* nextA;  // 0x10 next arc in a's list
    struct COMPARC* nextB;  // 0x14 next arc in b's list
    struct COMPARC* prevA;  // 0x18
    struct COMPARC* prevB;  // 0x1c
};
// wpatd
struct WPACONSTINFO {                       // 0x10 bytes
    u8    kind;                                     // 0x00
    u8    pad01[7];
    union {                                         // 0x08
        i64    ival;                                // kind 1
        u32*   fval;                                // kind 2: the 3 words of a long double
        SSR*   ssr;                                 // kinds 3, 4, 5
    } v;
};
// wpatd
struct CONSTGLOBINFO {                      // 0x18 bytes
    SSR*  ssr;                                      // 0x00 the global
    int   f04;
    WPACONSTINFO info;                              // 0x08
};
// wpatd
struct CONSTPARAMINFO {                     // 0x18 bytes
    u8    pos;                                      // 0x00 parameter position, 1-based
    u8    pad01[7];
    WPACONSTINFO info;                              // 0x08
};
// lur
struct CONS_CELL {
    TUPLE* iv;                  // 0x00 copy of the IV leaf
    TUPLE* step;                // 0x04 copy of the step
    TUPLE* instr;               // 0x08 the add/sub instruction
    int    dom;                 // 0x0c LurStrideDominates result
    int    postdom;             // 0x10 LurStridePostDominatesFullAnalysis result
    struct CONS_CELL* next;     // 0x14
};
// p2symtab
#pragma pack(push, 1)
struct COREXT { struct SSR* owner; void* other; struct tagCORSIG* sig; int f0c; int token; u8 kind; u8 f15[8]; };
#pragma pack(pop)
// lowerw
struct CORSIG { u32 len; u8 data[1]; };
// mdlistw
struct CORSIGBLOB { unsigned len; unsigned char data[1]; };
// mod
struct CORSIGNODE { struct CORSIGNODE* next; unsigned key; void* sigA; void* sigB; };
// utccom
struct CObjectContrib {     // 0x0c [utccom.h]
    void* contrib;                  // 0x00 section contribution record (PHYSSECT-like)
    long refs;                      // 0x04
    const void* vt;                 // 0x08 XObjectContrib
};
// unicode
struct CPINFO_ { unsigned MaxCharSize; unsigned char DefaultChar[2]; unsigned char LeadByte[12]; };
// utccom
struct CPublicSym {         // 0x0c [utccom.h]
    void* sym;                      // 0x00 global symbol (+4 name, +8 owner, +0xc def, +0x20 flags)
    long refs;                      // 0x04
    const void* vt;                 // 0x08 XPublicSym
};
// interf
struct CSEVALUE {
    u8    kind;             // 0x00 CSEV_*
    u8    pad[3];
    u32   a;                // 0x04 CONST: leaf; SYM/DATAADDR: SYM*; CODEADDR: SSR*; OP: opcode; INDIR: base value
    u32   b;                // 0x08 OP: first operand value; INDIR: the TK_INDIR leaf
    u32   c;                // 0x0c OP: second operand value (0 = unary)
};
// sehgenw
struct CSNODE { struct CSNODE* next; int state; int high; };
// cstream
struct CSTREAM_GUID { unsigned long Data1; unsigned short Data2, Data3; unsigned char Data4[8]; };
// cstream
union CSTREAM_LARGE { struct { unsigned long lo; long hi; } u; __int64 q; };
// cstream
struct CStream {
    void** vtbl;                                    // 0x00 CStream::vftable
    int (__fastcall* write)(void* buf, unsigned cb);// 0x04 the callback Write forwards to (CoffWriteMeta_8): nonzero = ok
    int refs;                                       // 0x08 reference count
    unsigned long pos;                              // 0x0c bytes written so far (the callback updates it)
};
// dbg
struct CVLINE { u32 off; u32 line; };
// dbg
struct CVLINEARR { GBUF b; CVLINE inl[256]; u32 count; };
// optdbg
#pragma pack(push, 1)
struct CVRANGE10 { u32 offStart; u16 isectStart; u32 cbRange; };
#pragma pack(pop)
// optdbg
struct CV_lvar_addr_range { u32 offStart; u16 isectStart; u32 cbRange; };
// imeta
typedef enum CorElementType CorElementType_;
// dag
typedef void (__fastcall *DAGEDGECTOR)(DAGNODE* src, DAGNODE* dst, DAGEDGE* e, unsigned kind);
// dag
struct DAGGRAPH {
    GRAPH g;                // 0x00 node_size 0x44, edge_size 0x18, heap 7
    int   nnodes;           // 0x24 DagBuildGraph: Dag_NodeCount
    int   nedges;           // 0x28 DagBuildGraph: Dag_EdgeCount
    u8    f2c[0x38 - 0x2c];
};
// dag
typedef void (__fastcall *DAGNODECTOR)(DAGNODE* node);
// dag
struct DAGREF {
    union { SYM* sym; TUPLE* leaf; };   // 0x00 symbol (Sym lists) or memory-reference leaf (Tup lists)
    DAGNODE* node;                      // 0x04 the node that references / defines it
    struct DAGREF* next;                // 0x08
};
// pogo
struct DATAINIT { struct DATAINIT* next; unsigned sym; struct DATAINIT* list; };
// mdmisc
struct DATALIST { struct DATALIST* next; SSR* ssr; SSR* seg; };
// optdbg
struct RELOC { int kind; int off; void* sym; void* sym2; };
// optdbg
struct DBGSYMS {
    u32 type;               // 0x000
    GBUF sym;               // 0x004 SymbolBuffer<1024>
    u8 symInl[0x400];       // 0x014
    u32 symSize;            // 0x414 bytes written
    GBUF rel;               // 0x418 Array<Relocation,16>
    RELOC relInl[16];       // 0x428
    u32 relCount;           // 0x528
};
// dbcheck
struct DBTMPNODE { struct DBTMPNODE* next; SYM* sym; };
// dbcheck
struct DBTMPREGS { int count; DBTMPNODE* bucket[0x3fd]; };
// p2symtab
#pragma pack(push, 1)
struct DECNAMEINFO { const char* name; int prefix; u32 orFlags; u8 orAttr2; int caseSens; int stop; };
#pragma pack(pop)
// interf
struct DEFINFO {
    SYM*   sym;             // 0x00 defined symbol [C]
    void*  list04;          // 0x04 list walked per def (ComputeReachingDefs, SymReachingDefs) [C use, I type]
    SBV*   srcDefs;         // 0x08 defs whose values flow into this def (ItfFlagParamsGoingGlobal walks it) [C]
    u32    f0c;
    TUPLE* def;             // 0x10 defining instruction [C]
    int    goesGlobal;      // 0x14 1 = the value escapes (ProcessOprGoingGlobal sets it) [C]
};
// optdbg
#pragma pack(push, 1)
struct DEFRANGE2_REC { u16 len; u16 type; u32 symid; u32 strId; u16 count; };
#pragma pack(pop)
// optdbg
#pragma pack(push, 1)
struct DEFRANGE_REC { u16 len; u16 type; u32 symid; u32 strId; };
#pragma pack(pop)
// interf
struct DEREFPAS {
    struct DEREFPAS* next;  // 0x00 [C]
    unsigned pas;           // 0x04 [C]
    unsigned basePas;       // 0x08 PAS index of the pointer's own set [C]
    SYM*   sym;             // 0x0c deref SYM: offset at +0x24 [C]
    int    size;            // 0x10 bytes accessed (SetDerefSymBits) [C]
    u32    flags;
};
// mod
struct DIFFSIZE { struct DIFFSIZE* next; SSR* a; SSR* b; };
// ehexcept
struct DILIST { INITNODE* head; INITNODE** slot; };
// dbg
struct RELARR16 { GBUF b; RELOC inl[16]; u32 count; };
// dbg
struct SB1K  { GBUF b; u8 inl[0x400]; u32 size; };
// dbg
struct DebugSSubsection { u32 type; SB1K sym; RELARR16 rel; };
// dbg
struct DebugSFrameData { DebugSSubsection s; FUNC* func; };
// dbg
struct DebugSLines {
    DebugSSubsection s;
    u32 offCon; u16 segCon; u16 flags; u32 cbCon;       // 0x52c CV_LineSection header: filled by InitLineNumbersForCon
    u32 fileId;                                         // 0x538 current file block: its file id (string table offset)
    u32 nLines;                                         // 0x53c lines in the block (set by FlushFileBlock)
    u32 cbBlock;                                        // 0x540 block size in bytes, starts at 0xc
    CVLINEARR lines;                                    // 0x544
    GBUF cols; u8 colsInl[0x400]; u32 colsCount;        // 0xd58 column table: GrowableBuffer, 0x400 inline, count
};
// dbg
struct RELARR64 { GBUF b; RELOC inl[64]; u32 count; };
// dbg
struct DebugSSectionWriter {                    // base of V6/V7 writers: 0x1430 bytes [C]
    SSR* sym;                                           // 0x000 the debug section symbol (.debug$S / .debug$F ...)
    ARR4K data;                                         // 0x004 bytes of the section so far
    RELARR64 rel;                                       // 0x1018 relocations against the section
    int lastSub;                                        // 0x142c offset in data of the last subsection header, -1 none
};
// dbg
struct DebugSSymbols { DebugSSubsection s; };
// sehgenw
struct EHAUX {
    void*  f00;                 // OPCATCH: the EHCATCH (OPEHTRY: -); transform sets -1 on the new catch
    void*  f04;                 // OPCATCH: the EHINFO (or the exception type SSR before the transform)
    union {
    void*  f08;                 // OPEHFINALLY/OPEHFAULT: the EHFINALLY
    u32    flags08;             // [ehexcept] PUSHSTATE/DTORACTION/POPSTATE: flags (low 3 bits kind; 0x10 dead, 0x20, 0x40, 0x80, 0x100)
    };
    void*  f0c;                 // OPEHTRY: the EHTRY
    int    f10;                 // try nesting depth (this module numbers it)
    u8     f14;                 // bit0 set on the records this module makes
    u8     pad15[3];
};
// sehgenw
struct EHCATCH {        // getmem(0, 0x34)
    struct EHCATCH* next;       // 0x00
    SYM*   f04;                 // 0x04
    u32    isLast;              // 0x08
    SSR*   type;                // 0x0c exception type, 0 = catch(...)
    SSR_LABEL* label;           // 0x10
    union { SSR* obj; SSR* f14; };          // 0x14 catch object (front-end symbol) [f14: ehexcept]
    TUPLE* endLabel;            // 0x18
    int    f1c;
    TUPLE* scopeExit;           // 0x20
    union { TUPLE* handlerLabel; int f24; };    // 0x24 the funclet entry label this module makes (0 before) [f24: ehexcept]
    int    stateHigh;           // 0x28
    int    stateLow;            // 0x2c state number given by ComEhRecalcStates
    FUNC*  funclet;             // 0x30 the handler's funclet
};
// lowerw
struct EHCLAUSE { TUPLE* handler; u32 f4, f8, fc; struct EHCLAUSE* next; };
// sehgenw
struct EHFINALLY {      // getmem(0, 0x1c)
    int    isFault;             // 0x00
    SSR_LABEL* label;           // 0x04
    int    f08;
    int    f0c;
    union { TUPLE* scopeExit; int f10; };   // 0x10 [f10: ehexcept]
    int    stateHigh;           // 0x14
    int    stateLow;            // 0x18
};
// ptinl
struct EHFLAG { struct EHFLAG* next; SYM* sym; };
// ehexcept
struct EHFLAGS { struct EHFLAGS* next; SYM* sym; u32 bits; };
// ssa_seh
struct EHFLAGSNODE { struct EHFLAGSNODE* next; SYM* sym; };
// sehgenw
struct EHINFO {
    struct EHINFO* hashNext;    // 0x00 _EHInfo_Hash bucket chain
    struct EHINFO* rootNext;    // 0x04
    struct EHINFO* outer;       // 0x08 enclosing state
    struct EHINFO* orig;        // 0x0c
    u32    kindFlags;           // 0x10
    u32    state;               // 0x14 state number
    int    parentState;         // 0x18 outer's state, -1 at the root
    TUPLE* list;                // 0x1c
    SSR_LABEL* funcletLabel;    // 0x20
    int    flagBit;             // 0x24
    SYM*   flagSym;             // 0x28
    int    f2c, f30;
    struct FUNC* funclet;       // 0x34 the state's funclet (EhMakeFunclet), its body holds the destructor calls
    int    f38, f3c;
    struct EHTRY* tryDtor;      // 0x40
};
// ehexcept
struct EHLIST { struct EHLIST* next; struct EHLIST* prev; struct EHLIST* last; void* data; };
// ehexcept
struct EHNODE { struct EHNODE* next; TUPLE* data; };
// sehgenw
struct EHTRY {          // getmem(0, 0x4c)
    struct EHTRY* next;         // 0x00
    struct EHTRY* outer;        // 0x04
    EHINFO* state;              // 0x08
    int    id;                  // 0x0c
    int    tryLow;              // 0x10
    int    tryHigh;             // 0x14
    int    catchHigh;           // 0x18
    int    ncatch;              // 0x1c
    EHCATCH* catches;           // 0x20 first catch
    EHCATCH* lastCatch;         // 0x24
    TUPLE* tuple;               // 0x28 the OPEHTRY tuple
    SSR*   catchTable;          // 0x2c
    SSR_LABEL* label;           // 0x30
    int    f34;
    TUPLE* endLabel;            // 0x38 (WvmEhMakeFault stores the fault tuple here)
    int    f3c;
    EHFINALLY* finally;         // 0x40
    u32    flags;               // 0x44
    TUPLE* scopeExit;           // 0x48
};
// stack
struct EHTRYREC { struct EHTRYREC* next; int f04; SSR* ssr; int f0c[5]; int f20; };
// interf
struct EH_INFO {
    u8     f00[0x34];
    FUNC*  func;            // 0x34 the funclet's function [C]
};
// p2symtab
struct EMITNODE { struct EMITNODE* next; struct EMITNODE* prev; INITIL* init; int f0c; };
// encode
struct ENCEMIT { struct ENCEMIT* next; struct ENCEMIT* prev; void* init; MODULE* mod; };
// wpatd
struct ENTRYLIST { struct ENTRYLIST* next; SSR_FUNC* e; };
// wpatd
struct EPLIST { struct EPLIST* next; SSR_FUNC* e; };
// except
struct EXCNODE { SEHINFO* ti; struct EXCNODE* next; };
// sehgenw
struct EXNODE { SEHINFO* rec; struct EXNODE* next; };
// sse
struct EXPRLIST { EXPRTREE* first; EXPRTREE* last; };
// sse
struct EXPRTREE {
    struct EXPRTREE* next;     // 0x00
    struct EXPRTREE* link;     // 0x04 chain of the 0x2a1 trees (SseBuildExprList result)
    EXPRTUP* tups;             // 0x08
    int      marker;           // 0x0c
    int      num;              // 0x10
    int      near1, near2;     // 0x14, 0x18
    int      state;            // 0x1c 0 undecided, 1 keep x87, 2 convert to xmm, 3 forced x87
};
// sse
struct EXPRTUP { struct EXPRTUP* next; TUPLE* t; };
// dll
struct EXPTRS { EXREC* rec; void* ctx; };
// dll
struct EXREC { unsigned code, flags; struct EXREC* next; void* addr; unsigned nparams; unsigned info[15]; };
// factor
struct FACTHASH {
    struct FACTHASH* next;      // 0x00
    TUPLE* term;                // 0x04
    int count;                  // 0x08 occurrences
    int weight;                 // 0x0c byte at term+0x12, plus 1
};
// fpreg
struct FCOMFORM { int opcode; int fnstsw; int extraPop; int needTest; };
// getattr
struct FENODE {
    int   op;                   // 0x00 p1 opcode
    TY    ty;                   // 0x04 c2 type word (do_type)
    u16   fl;                   // 0x06 0x800 [attr 0x400 type with bit 0x1000], 0x1000 managed, 0x2000 aligned, 0x4000 op 0x27
    int   size;                 // 0x08 byte size for block types (class 6/7)
    int   f0c;
    union {                     // 0x10
        i64   ival;             //      integer constant (class 6, 0xd, 0x11)
        u32   fval[3];          //      long double constant (class 6)
        int   lo;               //      class 0x14 first value; class 0x15: SSR*
        void* p;                //      class 0x17: string; class 0x15: SSR*
    } v;
    int   f1c;
    SSR*  sym;                  // 0x20 symbol (looked up through FUNC.symtab); class 0x19: the type index
    union {                     // 0x24
        u8    b; short s; int i; SSR* sym2;
    } x;
    u8    align;                // 0x28 log2 alignment (do_type)
};
// fg
struct FGDEADLABEL { struct FGDEADLABEL* next; TUPLE* label; };
// p2symtab
struct FILEENT { struct FILEENT* next; u32 key; unsigned short* name; u8* hash; };
// p2pragma
struct FILEENT_ { int f00, f04; int name; };
// mod
struct FILEMAPLIST {    // _FileMapList entries (malloc)
    struct FILEMAPLIST* next;   // 0x00
    struct FILEMAPLIST* prev;   // 0x04
    unsigned short* name;       // 0x08 file name (malloc)
    void* mapped;               // 0x0c mapped view
    unsigned size;              // 0x10
    int idflags;                // 0x14 low 24 bits = file id (ModGetILMap), bit 24 (0x1000000) = drop at ModReleasePchs
};
// p2symtab
struct FILENAMESTRINGITEM { struct FILENAMESTRINGITEM* next; unsigned short* name; u8* bytes; u32 hash; };
// except
struct FILTERNODE { SYM* sym; struct FILTERNODE* next; };
// mdmisc
struct FLEXCAND { struct FLEXCAND* next; TUPLE* tuple; SBV* regs; };
// misc
struct FLOATREC { struct FLOATREC* next; u32 value[3]; int size; SSR* ssr; int offset; };
// fpreg
struct FPARITHTAB { int action; int swap; };
// fpreg
struct tagX87STK {
    int      gfToSt[8];     // 0x00 GFx -> ST register number (0x2f = ST0 ...), 0 = not on the stack
    TUPLE*   gfLeaf[8];     // 0x20 copy of the leaf that defined it
    int      stToGf[8];     // 0x40 slot ((st - top) + 1) & 7 -> GF register number (0x1f + n), 0 = empty
    int      top;           // 0x60 depth: number of values on the stack
    u32      wantMask;      // 0x64 GFx bits wanted at the block boundary (entry stack: live on entry, stk: live on exit)
    u32      liveMask;      // 0x68 GFx bits currently on the stack
    int      mapped;        // 0x6c this stack is known / the block has been mapped
};
// fpreg
struct FPBLK {
    GRNODE   n;             // 0x00
    TUPLE*   first;         // 0x1c
    TUPLE*   end;           // 0x20
    struct FPBLK* wlNext;   // 0x24 worklist link
    int      f28;           // 0x28 1 = airlock block made by the mapper
    int      f2c;           // 0x2c 1 = block has been finalized
    int      hasFP;         // 0x30 the block has x87 instructions
    u32      genMask;       // 0x34 GFx live on entry (used before defined)
    u32      killMask;      // 0x38 GFx defined in the block
    u32      and3c, and40, and44, and48, and4c;   // 0x3c..0x4c entry/exit set combinations
    X87STK   entry;         // 0x50 stack model at entry
    X87STK   stk;           // 0xc0 stack model while mapping, at exit afterwards
};
// fpreg
typedef TUPLE* (__fastcall *FPHANDLER)(X87STK*, FUNC*, BLOCK*, TUPLE*);
// fpo
struct FPOKEY { int key; int strOff; struct FPOKEY* next; };
// emit
struct FPOREC { unsigned char pad0[0x44]; unsigned f44; unsigned char pad48[0x18]; unsigned f60; unsigned f64;
                        unsigned char pad68[8]; unsigned f70; };
// fpo
struct FRAMEDATA {
    unsigned start;         // 0x00 RVA-relative start of the block (from the function start)
    unsigned cbBlock;       // 0x04
    unsigned cbLocals;      // 0x08
    unsigned cbParams;      // 0x0c
    unsigned cbStkMax;      // 0x10
    unsigned program;       // 0x14 string-table offset of the program (FpoAddFunc)
    unsigned short cbProlog;// 0x18
    unsigned short cbSavedRegs; // 0x1a
    unsigned flags;         // 0x1c bit0 SEH, bit1 C++ EH, bits1.. see FpoBeginframedata
};
// fpo
typedef void (__fastcall *FRAMEDATACB)(void* ctx, FRAMEDATA* fd);
// interf
struct FUNCINTERF {
    FUNCINTERF* next;       // 0x00 [C]
    u32    f04, f08;
    PASNODE* pas;           // 0x0c syms live across the setjmps it may return to (src SYMSET) [C]
    unsigned pasIndex;      // 0x10 [C]
};
// globdf
struct GDFBLK {
    GRNODE n;                   // 0x00
    TUPLE* first;               // 0x1c
    TUPLE* end;                 // 0x20
    SBV*   liveGen;             // 0x24 GdfCalcGenKillForLiveDead: syms read before written
    SBV*   liveKill;            // 0x28 syms written
    SBV*   liveIn;              // 0x2c shared with the lexical predecessor's liveOut when it is the only pred (flags 0x100000)
    SBV*   liveOut;             // 0x30
    SBV*   deadGen;             // 0x34 syms dead at entry (written before read, killed by a def)
    SBV*   deadKill;            // 0x38
    SBV*   deadIn;              // 0x3c
    SBV*   deadOut;             // 0x40
    SBV*   availGen;            // 0x44 GdfCalcGenKillForAvail
    SBV*   availKill;           // 0x48
    SBV*   availAltered;        // 0x4c
    SBV*   availIn;             // 0x50
    SBV*   availOut;            // 0x54
    SBV*   f58;                 // 0x58 cleared
    SBV*   loopAvailIn;         // 0x5c loop-level available expressions at entry
    SBV*   loopAvailOut;        // 0x60
};
// interf
struct GEHREC { u32 f00, f04; SYM* stateSym; };
// mdmisc
struct GENSET { u32 f[9]; u32 regmask; u32 rest[91]; };   // 0x194 bytes (MscSWRestoreAtEndOfBlock's frame)
// globopt
#pragma pack(push, 1)
struct GOPTINIT {
    int   f0;                   // 0x00 1 = plain data
    int   f4;                   // 0x04 0 for wcslen
    int   kind;                 // 0x08 6 = data behind a pointer, else inline
    u16   size;                 // 0x0c bytes
    union { char* ptr; char b; short w; int d; __int64 q; char pad[0xc]; } v;   // 0x0e: the data, inline when it fits
    int   f1a;                  // 0x1a 1 = one item
};
#pragma pack(pop)
// misc
struct GSNODE { struct GSNODE* next; SYM* sym; };
// coff
struct GUID_ { unsigned long d1; unsigned short d2, d3; unsigned char d4[8]; };
// msil
typedef void* HANDLE;
// dbg
struct HASHARR { GBUF b; u8 inl[0x1800]; u32 nrows; u32 used; };
// misc
struct HASHENT { struct HASHENT* next; unsigned long key; unsigned long value; };
// gc
struct HASHENTRY {
    struct HASHENTRY* next;     // 0x00
    u32   opcode;               // 0x04
    int   f08;
    TUPLE* operands;            // 0x0c first operand leaf; its h.next is the second
};
// optdbg
struct HA_SYM_ITER { int pos; int nrows; SYMROW* rows; };
// optdbg
struct TUPPAIR { TUPLE* key; ARR_U32_16* arr; };
// optdbg
struct TUPROW { u32 state; TUPPAIR p; };
// optdbg
struct HA_TUP { GBUF b; TUPROW inl[1024]; u32 nrows; u32 used; };
// dbg
struct HPAIR { u32 keyLo; u32 keyHi; u32 value; u32 pad; };
// utccom
typedef long HR;
// dbg
struct HROW { u32 state; u32 pad; u32 keyLo; u32 keyHi; u32 value; u32 pad2; };
// lower
struct I64LIBENT { int op; int name; int regs[3]; };
// utccom
struct IFENTRY { const COMGUID* iid; int off; };
// coffemit
struct IFILE {              // tagIFILE, 0x40 bytes: 0x28 inline bytes, then a circular list of 500-byte buffers [il.h]
    COFF_BUF* tail;                 // 0x00 last buffer (tail->next = first); 0 while only the inline bytes are used
    u32 flushed;                    // 0x04 bytes in earlier buffers (0x28 once the inline bytes are full)
    u32 cur;                        // 0x08 bytes used in the current buffer
    u8  inl[0x28];                  // 0x0c
    COFF_TMPREC* tmp;               // 0x34 spilled to the tmp file
    struct IFILE* next;             // 0x38 spill order
    u8  flags;                      // 0x3c bit0 (arg a), bit1 spilled, bit2 no data (bss)
    u8  pad[3];
};
// iltcg
struct ILTCGOBJ { unsigned char f00[0x4c]; unsigned size[8]; unsigned offset[8]; };
// optdbg
struct ILivenessCallback { const struct ILivenessCallbackVtbl* vt; };
// optdbg
struct ILivenessCallbackVtbl {
    void (__fastcall* ProcessBlockEnd)(ILivenessCallback* self, const struct CControlBlock* b, const SymSet* live);
    void (__fastcall* ProcessBlockStart)(ILivenessCallback* self, const struct CControlBlock* b, const SymSet* live);
    void (__fastcall* ProcessLiveVars)(ILivenessCallback* self, const struct CControlBlock* b, TUPLE* t,
                                       const ARR_OPERAND_64* defs, const ARR_OPERAND_64* uses, const SymSet* live);
};
// coff
struct IMAGE_RELOC { unsigned VirtualAddress; unsigned SymbolTableIndex; unsigned short Type; };
// oograph
struct IMDI { void** vt; };
// globregs
struct IMMEDNODE {
    struct IMMEDNODE* next;     // 0x00
    SYM*  sym;                  // 0x04 SK_COMPLEX pseudo sym of the constant, or a kind 7/8 global
    i64   useCost;              // 0x08 profile weight of its uses as a memory operand / source (SpillCheapSyms)
    i64   enterCost;            // 0x10 profile weight of the enterloads
    int   nUses;                // 0x18
    int   nEnters;              // 0x1c
    int   inSyms;               // 0x20 referenced as a sym operand: never dropped
};
// mod
struct IMPORTNODE { struct IMPORTNODE* next; SSR* imp; SSR* twin; };
// globopt
struct INITHDR { int f0; INITREC* list; };
// cinfo
struct INITIL {                 // initializer record, getmem(4, 0x1e); free list InitilFreeList, link at +8 (gz.c, p2symtab.c)
    int   kind;                         // 0x00
    union { struct INITIL* sub; struct INITIL* child; };   // 0x04 (misc: the init-list chain, MscDoInitIl returns &in->sub;
                                        //      p2symtab: first value node / next value node)
    union {
        struct INITIL* next;            // 0x08 free-list link while free
        unsigned type;                  // 0x08 misc: iltype of the value (MscDoInitIl, MscFloatConst)
        void* link;                     // 0x08 p2symtab: next initializer on the module list (value node: form / key)
    };
    union { int f0c; unsigned short size16; /* misc: data byte size (MscFloatConst TY_SIZE) */
            int size; /* p2symtab: offset of the initializer (value node: length/offset) */ };
    union { int f10; u32 key; };        // 0x10 (misc: SSR key in MscFloatConst; low byte in MscDoInitIl); p2symtab: key
    // misc: unaligned 0x0e data (v0 0x0e, v1 0x12) and 0x1a count: accessor macros in the modules
    union { int f14; struct SSR* sym; };    // 0x14 p2symtab: the symbol, once bound
    union { int f18; u32 flags; };          // 0x18 p2symtab: bit0 done, bit1 on the module's emit list
    short f1c;
};
// list
struct INITITEM {
    int    kind;                // 0x00 0 pad (ORG delta), 1 data, 2/0x14 symbol address, 4 align, 6/0x16 TOKEN, 8 ORG
    struct INITITEM* next;      // 0x04
    int    ty;                  // 0x08 data: base type (5 = float, 6 = block of bytes); symbol: key; align: alignment; ORG: position
    int    addend;              // 0x0c data: byte size (u16, 0x0c..0x0d overlaps the next); symbol: addend
    char   data[12];            // 0x10..0x1b (data at 0x0e, count at 0x1a: see the accessors)
};
// globopt
#pragma pack(push, 1)
struct INITREC {
    u32   kind;             // 0x00 1 data bytes, 2 address of a symbol, 8 skip, 16 data (no value), 22 skip
    struct INITREC* next;   // 0x04
    union {                 // 0x08
        u32   valKind;      //      kind 1: 6 = byte string (bytes), else an inline scalar of `size` bytes
        int   skip;         //      kind 8: bytes skipped
        int   key;          //      kind 2: key of the addressed symbol (SsrInitSymLookup)
    };
    union {
        struct {
            u16   size;     // 0x0c kind 1 / 16: bytes per element
            union {
                u8*   bytes;// 0x0e valKind 6: the bytes
                u8    inl[12];  // 0x0e otherwise: the value itself
            };
        };
        struct {
            int   offset;   // 0x0c kind 2: offset added to the symbol
            s8    asize;    // 0x10 kind 2 / 22: bytes
        };
    };
    int   count;            // 0x1a kind 1: repeat count
};
#pragma pack(pop)
// p2symtab
struct INITSEGNODE { struct INITSEGNODE* next; SSR* seg; };
// p2symtab
enum INIT_TYPE { INIT_DATA = 0, INIT_CODE = 10, INIT_ALT = 0x15 };
// inline
struct INLINECONSTS { int v[0x2d]; };
// inline
struct INLSAVINGS {
    union {
    int b0;                 // 0x00 bytes folded away by constant arguments (InlBenefitForScope)
    int benefit;            // 0x00 pogocg's name
    };
    union {
    int ncmp;               // 0x04 number of compares recorded in cmps[]
    unsigned n;             // 0x04 pogocg's name
    };
    int argCost;            // 0x08 B2: 1 + per-argument cost
    union {
    struct {
    int b3;                 // 0x0c B3: scopes decided in a loop
    int nCodeAddr;          // 0x10 code-address arguments
    int nDataAddr;          // 0x14 data-address arguments
    int nConst;             // 0x18 constant arguments
    int nPure;              // 0x1c B7: code-address arguments of side-effect-free functions
    };
    int extra[5];           // 0x0c pogocg: b3..nPure as written to the .pgd (PogoDbWriteExtraInlSavings)
    };
    union {
    struct PARAMCMP* cmps[1];   // 0x20
    struct PARAMCMP* ent[1];    // 0x20 pogocg's name
    };
};
// inline
struct INLWARN {            // queued inliner warning (getmem(7, 0x20), free list 0x10d190c8)
    struct INLWARN* next;           // 0x00
    unsigned level;                 // 0x04
    int      number;                // 0x08 warning number
    u16*     text;                  // 0x0c wide copy of the text
    int      baseLine, line;        // 0x10, 0x14 _BaseLineNumber / _LineNumber when queued
    MODULE*  module;                // 0x18
    u16*     modname;               // 0x1c
};
// lowerflt
struct INTRINNAME { const char* name; int f4, f8, fc; };
// mdmisc
struct INTRINOP { u32 opcode, f4, f8; };
// cgintrin
struct INTRINTAB { u32 intrin; u32 opcode; u32 f8, fc, f10, f14, f18, f1c; };
// optdbg
struct ISymIdCallback {
    const struct ISymIdCallbackVtbl* vt;
};
// optdbg
struct ISymIdCallbackVtbl {
    void (__fastcall* GetDefsAndUsesForInstruction)(ISymIdCallback* self, TUPLE* t, ARR_OPERAND_64* defs, ARR_OPERAND_64* uses);
};
// hash
struct ITFBVPAIR { unsigned pas; SBV* bv; struct ITFBVPAIR* next; };
// interf
struct ITFCALLLIST { struct ITFCALLLIST* next; TUPLE* call; };
// interf
struct ITFCONSTDEREF {
    struct ITFCONSTDEREF* next; // 0x00 [C]
    unsigned pas;           // 0x04 the leaf's PAS index (>= FirstValueNumber) [C]
    unsigned newPas;        // 0x08 NextPasIndex++ [C]
};
// interf
struct ITFEHAUX {
    ITFEHCATCH* catchInfo;  // 0x00 OPCATCH [C]
    EH_INFO* eh;            // 0x04 OPPUSHSTATE/OPPOPSTATE/OPNEWSTATE: the funclet record (part d EH_FUNCLET) [C]
    u32    state08;         // 0x08 OPPUSHSTATE: low 3 bits 4 = asynchronous EH state [C use, I meaning]
    ITFEHTRY* tryRec;       // 0x0c [C]
    int    wvmSlot;         // 0x10 OPCATCH under WVM: > 0 argument n, < 0 local -n (WvmArgSyms/WvmLocalSyms) [C]
    u8     f14[0x1c - 0x14];
    SSR_LABEL* endLabel;    // 0x1c OPFINALLYEND/OPEHFINALLYEND: the handler starts after this label [C]
    u8     f20[0x38 - 0x20];
    TUPLE* body;            // 0x38 OPFINALLY/OPEXCEPT/OPFILTERSTART/OPEHFINALLY: first tuple of the handler [C]
    u32    f3c;
    u32    flags40;         // 0x40 OPFINALLYEND bit 1: the finally also reads memory (src SYMSET) [C use]
    SSR*   var44;           // 0x44 OPFINALLY: a user variable the finally defines [C]
};
// interf
struct ITFEHCALL { struct ITFEHCALL* next; TUPLE* call; };
// interf
struct ITFEHCATCH { u8 f00[0xc]; u32 f0c; u8 f10[4]; SSR* var; };
// interf
struct ITFEHHANDLER {   // handler list of an OPEHTRY / OPCATCH try record
    struct ITFEHHANDLER* next;  // 0x00 [C]
    u8     f04[0x10 - 0x04];
    SSR_LABEL* label;       // 0x10 handler label (OPCATCH: the last tuple of the try body) [C]
    SSR*   var;             // 0x14 catch object (OPEHTRY adds its SYM's base to the PAS) [C]
};
// interf
struct ITFEHTRY {       // ITFEHAUX.tryRec
    u8     f00[0x20];
    ITFEHHANDLER* handlers; // 0x20 [C]
    u32    f24;
    TUPLE* tryTup;          // 0x28 the try's opening tuple (OPCATCH, OPFINALLY.. under /EHa-less WVM) [C]
    u8     f2c[0x40 - 0x2c];
    struct { u32 f00; SSR_LABEL* label; }* x40;     // 0x40 +4: label OPFINALLYEND starts from (WVM) [C]
};
// interf
struct ITFFUNCLET {
    u8     f00[8];
    struct ITFFUNCLET* next;    // 0x08 nested funclets [C]
    u8     f0c[4];
    u8     kind;            // 0x10 4 = has its own body to summarise [C]
    u8     f11[0x34 - 0x11];
    FUNC*  func;            // 0x34 the funclet's function [C]
    GOPTLIST* calls;        // 0x38 instructions (node +4) that get the funclet's PAS as a SYMSET source [C]
    PASNODE* pas;           // 0x3c summary points-at set (0 = not done yet) [C]
    unsigned pasIndex;      // 0x40 [C]
};
// interf
struct ITFINITVAL { SSR* ssr; SBV* vals; struct ITFINITVAL* next; };
// interf
struct PASRDLIST {
    PASRDLIST* next;        // 0x00 [C]
    unsigned pas;           // 0x04 PAS index [C]
    SBV*   defs;            // 0x08 reaching defs it was made for [C]
    BLOCK* blk;             // 0x0c block of the reference (ItfSameValue) [C]
    u32    f10;
    u32    flags;           // 0x14 bit 0: made for a dereference of a pointer copy (GetDerefIndex) [C]
};
// interf
struct ITFSYM {
    SBV*   defs;            // 0x00 the SYM's definitions, DefInfo indexes (SymReachingDefs) [C]
    unsigned dummyDef;      // 0x04 its dummy def (ItfGetDummyDefNo; part g's SYM_ITFDEFNUM) [C]
    PASRDLIST* rdList;      // 0x08 PAS indexes made for it (GetDerefIndex) [C]
    SYM*   derefs;          // 0x0c deref SYMs (GetDerefSym; chained through SYM.equivNext) [C]
    void*  x10;             // 0x10 getmem(7, 0x18) (NewDerefSym) [I type]
};
// interf
struct ITFSYMNUM { struct ITFSYMNUM* next; SYM* sym; unsigned num; };
// interf
struct ITFTRYREC {
    struct ITFTRYREC* next; // 0x00 [C]
    int    kind;            // 0x04 2 = __finally [C value, I meaning]
    u32    f08;
    int    state;           // 0x0c try level [C]
    u32    f10;
    int    parentState;     // 0x14 enclosing try level (SehDefaultTryLevel = none) [C]
    u32    f18;
    SSR_LABEL* begin;       // 0x1c [C]
    u8     f20[0x30 - 0x20];
    SSR_LABEL* end;         // 0x30 [C]
};
// interf
struct ITFTUPNODE { struct ITFTUPNODE* next; TUPLE* tup; };
// mod
struct KEPTNODE { struct KEPTNODE* next; SSR* ssr; };
// ssa_alias
struct KILLACT { OPTRENAME* thread; struct KILLACT* next; };
// msil
struct LABELOFFSETLIST { struct LABELOFFSETLIST* next; TUPLE* label; unsigned offset; };
// lglobmd
struct LGOLIST { struct LGOLIST* next; TUPLE* tup; };
// globregs
struct LIFETIME { struct LIFETIME* next; SBV* blocks; };
// list
struct LIFUNCTABLE {
    void (__fastcall *ModuleBegin)(unsigned short* name);                      // 0x00
    void (__fastcall *ModuleEnd)(void);                         // 0x04
    void* f08;
    void (__fastcall *FuncEnd)(void);                           // 0x0c
    void (__fastcall *ListInits)(initil* il);                   // 0x10 print one symbol's initializer
    void (__fastcall *AfterInstr)(TUPLE* instr, char* bytes, int nbytes);       // 0x14 (regs: instr ecx, bytes edx, nbytes stack)
    void (__fastcall *PrintCodeBytes)(long pos, int nbytes, char* bytes);       // 0x18 -FAc hex dump of the instruction's bytes
    SSR* (__fastcall *SegDef)(SSR* seg, int flag);              // 0x1c
    void (__fastcall *SegHeader)(SSR* seg, char* attr, int flag);   // 0x20 "name SEGMENT ..." line
    SSR* (__fastcall *SegEnd)(SSR* seg);                        // 0x24
};
// list
struct LILINE { unsigned line; struct LILINE* next; };
// dbg
struct LINEREC {    // dbg's view (a tuple-like record), and p2symtab's: a FUNC.lineInfo block record, getmem(0, 0x18) (getsym disasm)
    union { struct LINEREC* next; u16 w0; };            // 0x00 p2symtab: w0 = the record's byte at +0x47
    int kind; u8 b8; u8 fl9; u8 pad[2];
    union { int fc; struct { u16 f0c, f0e; }; };        // 0x0c p2symtab: zeroed
    int f10;
    union { struct { u16 line; u16 p16; }; struct LINEREC* lnext; };   // 0x14 p2symtab: next block record
    int f18; u8 cnt;
};
// vlines
struct LINRUN {
    struct LINRUN* next;    // 0x00 newer run (0 for the head)
    struct LINRUN* prev;    // 0x04 older run
    unsigned vfirst;        // 0x08 first virtual line
    unsigned vlast;         // 0x0c last virtual line so far
    unsigned pfirst;        // 0x10 physical line of vfirst
    unsigned short* file;   // 0x14 source file name
    struct tagSOURCEHASH* hash; // 0x18
};
// list
struct LISRC {          // getmem(4, 0x18): one source file the listing has switched to (LiSetCurSource)
    struct LISRC* next;         // 0x00 LiSrcList chain
    u16*   name;                // 0x04 file name (wide); compared against Filename
    FILE*  file;                // 0x08 _wfsopen(name, L"rb", _SH_DENYNO); closed when the 10-slot cache evicts it
    LILINE* lines;              // 0x0c this file's line list (saved by LiSetCurSource when it switches away)
    unsigned curLine;           // 0x10 the line the file was positioned at then
    u8     isOpen;              // 0x14 the FILE* is live
    u8     injected;            // 0x15 name starts with '*': compiler-injected code, no source to read
};
// misc
struct LIST { struct LIST* next; };
// ptinl
struct LISTNODE { struct LISTNODE* next; void* item; };
// optdbg
struct LIVERANGE { SYMBOL* sym; u32 strId; u32 start; u32 end; };
// optdbg
#pragma pack(push, 1)
struct LOCAL_REC { u16 len; u16 type; u32 a; u32 b; u16 flags; u32 c; u32 d; u8 zero[10]; };
#pragma pack(pop)
// dbg
struct LOCBLK { u16 depth; u16 pad; int start; int end; LOCSYMNODE* syms; int f10; struct LOCBLK* next; };
// dbg
struct LOCSYMNODE { struct LOCSYMNODE* next; SSR* sym; };
// lur
struct LUR {
    int    cls;                 // 0x00 lurClassTag: 1 do, 2 while, 3 do-while, 4 reduction, 6 one-if-iteration, 7 none,
                                //      0x10 block move, 0x12/0x13/0x14 rejected [I]
    int    level;               // 0x04 nesting level when classified (LurLoopLevel)
    int    f08;                 // 0x08 amount to keep (set when the trip count is a multiple)
    int    f0c;                 // 0x0c
    int    amount;              // 0x10 unroll amount
    int    peel;                // 0x14 peel count (3 or 0)
    int    f18, f1c;            // 0x18, 0x1c low words of two 64-bit classification values
    int    f20;
    int    f24, f28;            // 0x24, 0x28 tuple counts from LurDetermine*UnrollAmount [I]
    int    f2c;
    i64    tc;                  // 0x30 trip count
    TUPLE* init;                // 0x38 IV initial value (constant leaf) [I]
    TUPLE* limit;               // 0x3c IV limit
    TUPLE* step;                // 0x40 IV step
    TUPLE* iv;                  // 0x44 primary induction variable leaf
    int    f48, f4c;
    LURRED* reductions;         // 0x50
    LURTUP* freeList;           // 0x54 tuples to free after unrolling
};
// lur
struct LURINV { TUPLE* instr; int dup; };
// lur
struct LURMOVE { TUPLE* instr; BLOCK* blk; struct LURMOVE* next; };
// lur
struct LURRED {         // reduction list node (LurReductionsPresent), LUR.reductions
    TUPLE* init;                // 0x00 initial-value definition [I]
    TUPLE* instr;               // 0x04 the reduction instruction
    TUPLE* def;                 // 0x08 the update (add/sub) instruction
    struct LURRED* next;        // 0x0c
};
// lur
struct LURTUP { struct LURTUP* next; TUPLE* tup; };
// inline
struct MBALLO { struct MBALLO* next; TUPLE* alloc; TUPLE* intrin; };
// cgintrin
struct MBALLOMAP { struct MBALLOMAP* next; TUPLE* t; TUPLE* pos; };
// interf
typedef long (__stdcall* MDGETMEMBERPROPS)(void* self, u32 tok, u32* pClass, void* szMember, u32 cchMember,
                                            void* pchMember, u32* pdwAttr, void* ppvSig, void* pcbSig,
                                            void* pulRVA, void* pdwImpl, void* pdwCType, void* ppValue,
                                            void* pcchValue);
// interf
typedef long (__stdcall* MDGETMEMBERREFPROPS)(void* self, u32 tok, u32* pClass, void* szMember, u32 cchMember,
                                               void* pchMember, void* ppvSig, void* pcbSig);
// mdlistw
struct MDINIT {
    int kind;                   // 0x00 1 array, 2/0x14 address, 4 align, 8 org, 0x16 token; top level 0 / 0x15
    struct MDINIT* child;       // 0x04 first value node / next value node
    int len;                    // 0x08 IK_*: type class / alignment / byte count / symbol key
    unsigned short size;        // 0x0c bytes per element
    unsigned char v[14];        // 0x0e inline value (unaligned): v[0..7]; v+4 high dword; pointer for raw bytes
    int count;                  // 0x1a array repeat count
};
// interf
struct MDTYPEENT {
    u8    f00[0x1c];
    struct MDTYPEENT* next; // 0x1c [C]
    u32   token;            // 0x20 TypeDef token [C]
    u8    f24[0x34 - 0x24];
    u32   flags;            // 0x34 bit 0: writes through its this pointer are not dead-storable [C use, I meaning]
};
// wpautl
typedef enum MEMPOOL_ { MEMPOOL_RANGE = 0x11 } MEMPOOL_;
// lowerw
struct METAINFO {
    u32 f00, f04;
    void* sig;              // 0x08 the method's CorSig
    u32 fc;
    u32 token;              // 0x10 method def token
    u32 kind;               // 0x14 [I]
};
// interf
struct MGDFIELD { struct MGDFIELD* next; int token; int cls; long offset; };
// mod
struct MODEMIT { struct MODEMIT* next; SSR* ssr; };
// get_err
struct MSGENT { int id; unsigned short* str; };
// msil
typedef TUPLE* (__fastcall *MSILREADFN)(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);
// dbg
struct MemoryAllocationBlock { struct MemoryAllocationBlock* next; struct MemoryAllocationBlock* prev; u8 inUse; u8 pad[3]; u32 size; };
// dbg
struct ModFileHash { GBUF data; u8 inl[0x1000]; u32 dataSize; HASHARR hash; };
// mulshift
typedef enum MulOp {
    MO_NONE = 0, MO_NEG = 1, MO_ADDSH = 2, MO_SUBSH = 3, MO_RSUBSH = 4,
    MO_LEA2 = 8, MO_LEA3 = 9, MO_LEA4 = 10, MO_LEA5 = 11, MO_LEA8 = 12, MO_LEA9 = 13
} MulOp;
// mod
struct NAMEENT { struct NAMEENT* next; unsigned hash; SSR* ssr; };
// p2symtab
struct NAMENODE { struct NAMENODE* next; int f04; SSR* sym; };
// reader
struct NODE {
    int   op;                   // 0x00 p1 opcode (switch of RdrGetTuples)
    TY    ty;                   // 0x04
    union { u16 flags6; u16 ty2; u16 f06; };   // 0x06 0x4000 managed field, 0x1000 volatile
    u32   f08;                  // 0x08 size / bit position
    u32   f0c;
    u32   f10, f14;             // 0x10 / 0x14 value (low, high), pragma operand
    u32   f18, f1c;
    union { SSR* ssr; SSR_LABEL* label; u32 f20; };   // 0x20 symbol (labels, names, calls)
    union { u32 f24; short pragmaKind; };   // 0x24
    u8    f28;                  // 0x28 alignment
    u8    pad29[3];
    u32   rest;                 // clear word the reader zeroes before getattrib
};
// iltcg
typedef void (__fastcall *OBJFMETHOD)(OBJFOBJ* self);
// iltcg
struct OBJFOBJ { void** vt; int refs; };
// mod
struct OBJMAPLIST {     // per-object IL section map
    char f00[0xc];
    unsigned char* base[16];    // 0x0c mapped section by IL kind
    unsigned size[16];          // 0x4c section size
    int state[16];              // 0xac -1 = not mapped yet
};
// omp
struct OMPHELPERINFO {      // OmpHelperArray 0x10cecd10, 0x18 bytes each [C layout]
    const char* name;               // 0x00 "__vcomp_barrier"
    const char* wvmName;            // 0x04 decorated managed name "?_vcomp_barrier@@$$J0YAXXZ"
    u8    fenceCall;                // 0x08 OmpMakeHelperCall brackets the call with the 0x218/0x5f9 fence intrinsics
    u8    managed;                  // 0x09 under /clr: marks the library entry 0x40, passes the metadata token
    u16   pad;
    int   nargs;                    // 0x0c
    int   argEnc;                   // 0x10 WvmEncodeOmpArg argument
    const char* params;             // 0x14 WvmEncodeOmpParams string
};
// omp
enum OMPHELPER_ENUM {               // index into OmpHelperArray; names from the table's first column [C]
    OMPH_BARRIER = 0, OMPH_MASTER_BARRIER, OMPH_COPYPRIVATE_BROADCAST, OMPH_COPYPRIVATE_RECEIVE, OMPH_ENTER_CRITSECT,
    OMPH_FLUSH, OMPH_FORK, OMPH_FOR_DYNAMIC_INIT, OMPH_FOR_DYNAMIC_INIT_I8, OMPH_FOR_DYNAMIC_NEXT,
    OMPH_FOR_DYNAMIC_NEXT_I8, OMPH_FOR_STATIC_END, OMPH_FOR_STATIC_INIT, OMPH_FOR_STATIC_INIT_I8,
    OMPH_FOR_STATIC_SIMPLE_INIT, OMPH_FOR_STATIC_SIMPLE_INIT_I8, OMPH_LEAVE_CRITSECT, OMPH_MASTER_BEGIN,
    OMPH_MASTER_END, OMPH_ORDERED_BEGIN, OMPH_ORDERED_END, OMPH_ORDERED_LOOP_END,
    OMPH_REDUCTION_I1 = 22,         // ..+9: i1 i2 i4 i8 u1 u2 u4 u8 r4 r8
    OMPH_SECTIONS_INIT = 32, OMPH_SECTIONS_NEXT, OMPH_SET_NUM_THREADS, OMPH_GET_THREAD_NUM, OMPH_SINGLE_BEGIN,
    OMPH_SINGLE_END, OMPH_ATOMIC_ADD_I1 = 38                    // ..: atomic helpers up to 89
};
// omp
struct OMPSECTION {             // getmem(7, 0x1c): the case list handed to the switch generator [I layout]
    struct OMPSECTION* next;            // 0x00
    int f04;
    int lo, hi;                         // 0x08, 0x0c
    int lo2, hi2;                       // 0x10, 0x14
    TUPLE* label;                       // 0x18
};
// oograph
struct OOGRAPH {
    GRAPH g;                    // 0x00 heap 4, node_size 0x38, edge_size 0x10
    int   f24[4];
    OONODE* root;               // 0x34 System.Object's node (the first node made)
    struct OONODE** table;      // 0x38 the hash table below
};
// oograph
struct OOHASH { OONODE* bucket[OO_BUCKETS]; OOGRAPH* graph; };
// oograph
struct OONODE {
    GRNODE n;                   // 0x00 preds = edges from base classes, succs = edges to derived classes
    struct OONODE* hashNext;    // 0x1c bucket chain
    unsigned token;             // 0x20 metadata token (0x01xxxxxx typeref, 0x02 typedef, 0x1b typespec)
    unsigned scopeTok;          // 0x24 typeref: the typedef token it resolves to
    unsigned tdFlags;           // 0x28 TypeDef flags
    const wchar_t* name;        // 0x2c full name
    unsigned char etype;        // 0x30 CorElementType shortcut (1 = ELEMENT_TYPE_VOID)
    unsigned char pad31[3];
    unsigned fl;                // 0x34 bit0 has a static constructor, bit1 value type, bit2 has shortcut, bit3 might remote
};
// oograph
struct OOSCOPE { char f00[0x18]; IMDI* imd; };
// ssa_alias
struct OPTRENAME {
    int   state;                // 0x00 1 live, 3 killed
    BLOCK* blk;                 // 0x04 block that pushed it
    TUPLE* def;                 // 0x08 defining leaf
    int   hsh;                  // 0x0c hash number
    int   uses;                 // 0x10 use count
    struct KILLACT* kills;      // 0x14 kill actions threaded through this node
    struct OPTRENAME* prev;     // 0x18 node below it on the stack
    struct OPTRENAME* assocNext;// 0x1c associated (overlapping) definition
    struct OPTRENAME* assocSub; // 0x20
};
// lower
struct OPVECT { int op; int val; };
// p2symtab
struct ORDERNODE { struct ORDERNODE* next; struct ORDERNODE* prev; SSR* sym; };
// outline
struct OUTLINEREC {
    void* func;             // 0x00 the outlinee's FUNC; while queued, the FUNC it was split from
    void* symtab;           // 0x04 the outlinee's BESymTab
    u32   wvmUnsupported;   // 0x08 WvmUnsupportedCode
    int   isEntryPoint;     // 0x0c FIsEntryPoint
    u8    fltused;          // 0x10 Fltused
    u8    pad[3];
};
// stack
struct OVERLAY {                               // 0x14 bytes, getmem(0, 0x14); list _OverlayList
    int offset;             // 0x00 frame offset of the shared slot
    int size;               // 0x04
    SYMLIST* syms;          // 0x08 stack syms sharing it (SYMLIST: next, sym)
    SBV* bv;                // 0x0c under PogoFlag == 2: keys of the colour's syms (when more than one)
    struct OVERLAY* next;   // 0x10
};
// inline
#pragma pack(push, 1)
struct PARAMCMP {
    u8   cc;                // 0x00 condition code
    u8   flags;             // 0x01 bit0 recorded, bit1 unsigned, bit2/bit3 counted in savings->b3
    u8   param;             // 0x02 parameter index
    int  value;             // 0x03 constant compared against
    u8   f07[8];            // 0x07
    u16  wFalse;            // 0x0f
    u16  wTrue;             // 0x11
    u16  nA;                // 0x13
    u16  nB;                // 0x15
    struct PARAMCMP* pA;    // 0x17 sub-table when the compare is true
    struct PARAMCMP* pB;    // 0x1b sub-table when false
};
#pragma pack(pop)
// wpautl
struct PARAMMEMO {
    SSR*  ssr;                                      // 0x00 the formal's SSR
    struct PARAMMEMO* next;                         // 0x04
    CONSTPARAMINFO* constInfo;                      // 0x08
    WPARANGEPARAMINFO* rangeInfo;                   // 0x0c
    u8    pad10;
    u8    flags;                                    // 0x11 bit 0: restrict
    u8    pad12[2];
};
// interf
struct PASBVPAIR { PASBVPAIR* next; FBV* bv; unsigned pas; u32 fc; };
// hash
struct PASIDXNODE { struct PASIDXNODE* next; unsigned pas; };
// stack
struct PASITER { union { PASNODE* cur; PASNODE* n; /* globregs */ }; union { PASNODE* outer; PASNODE* save; /* globregs */ }; };
// interf
struct PASVALUE {
    struct PASVALUE* next;  // 0x00 [C]
    u32    size;            // 0x04 TY_SIZE of the reference [C]
    long   off;             // 0x08 constant offset (GetShapeAndOffset + disp) [C]
    char*  shape;           // 0x0c GetShapeAndOffset string; 0 for a lone symbol "S<n>" [C]
    unsigned num;           // 0x10 value number within the PAS (same shape = same number) [C]
    unsigned pas;           // 0x14 the new PAS index (NextPasIndex + n) [C]
};
// p2symtab
struct PCHFILE { int f00, f04; ILMAP il; char* name; int f18; MODULE* mod; };
// mod
struct PCHFILELIST {
    struct PCHFILELIST* next;   // 0x00 _PchList chain
    wchar_t* name;              // 0x04 name given by the IL (-Yu)
    ILMAP    map;               // 0x08 the mapped PCH IL stream (cur, base, aux = size)
    wchar_t* path;              // 0x14 name after -pchmap rewriting (== name when not adjusted)
    int      f18;               // 0x18
    MODULE*  owner;             // 0x1c module that carries the PCH (MODFLAG 0x40 on MODULE.flags444)
    unsigned char* id;          // 0x20 8-byte PCH signature (malloc), 0 when none
};
// misc
struct PCHMAP { struct PCHMAP* next; wchar_t* from; wchar_t* to; };
// mod
struct PCHMAPENT { struct PCHMAPENT* next; wchar_t* from; wchar_t* to; };
// interf
struct PEQINDIR {
    TUPLE* instr;           // 0x00 the instruction [C]
    TUPLE* indir;           // 0x04 its TK_INDIR operand [C]
    long   diff;            // 0x08 constant offset from the class head [C]
    struct PEQINDIR* next;  // 0x0c same base value [C]
    struct PEQINDIR* sub;   // 0x10 head only: references at a constant offset [C]
};
// oograph
typedef void (__stdcall *PFN_CLOSEENUM)(IMDI*, unsigned long henum);
// oograph
typedef long (__stdcall *PFN_ENUM)(IMDI*, unsigned long* henum, unsigned* tokens, unsigned long cMax, unsigned long* pc);
// oograph
typedef long (__stdcall *PFN_TYPEDEFPROPS)(IMDI*, unsigned tok, wchar_t* name, unsigned long cch, unsigned long* pch,
                                           unsigned long* flags, unsigned* extends);
// oograph
typedef long (__stdcall *PFN_TYPESPEC)(IMDI*, unsigned tok, const unsigned char** sig, unsigned long* cb);
// pogoinline
struct PGARCREF { PROBEINFO* info; SSR* sym; struct PGARCREF* next; unsigned flags; };
// pogoprepass
#pragma pack(push, 4)
struct PGCASE { int value; struct BLOCK* target; int f08, f0c; struct PGCASE* next; int f14; };
#pragma pack(pop)
// pogoprepass
#pragma pack(push, 4)
struct PGDARCREC { unsigned id; unsigned id2; unsigned sym; unsigned hasValue; };
#pragma pack(pop)
// pogocg
struct PGDCALLEE { int f00; unsigned callno; unsigned pathval; struct PGDSAV* sav; };
// pogoprepass
#pragma pack(push, 4)
struct PGDCASEREC { unsigned value; unsigned target; };
#pragma pack(pop)
// pogocg
struct PGDCGNODE { unsigned sym; unsigned flags; int f08; unsigned startopt; unsigned startinst; unsigned nparams; unsigned benefit; };
// pogoprepass
#pragma pack(push, 4)
struct PGDFGREC {
    unsigned id;            // 0x00 block number
    unsigned f04, f08;
    unsigned short nInstr;  // 0x0c
    unsigned short pad0e;
    unsigned short nArcs;   // 0x10
    unsigned short pad12;
    unsigned f14;
    unsigned flags;         // 0x18
    unsigned kind;          // 0x1c 0 jcc, 1 goto, 2/3 switch, 4 exit-like, 5/6
    unsigned target;        // 0x20 successor block number (-1 none)
    unsigned info;          // 0x24 branch id / switch id
    union { unsigned char b; unsigned ncases; } u28;     // 0x28
    union { unsigned f2c; PGDCASEREC* cases; } u2c;      // 0x2c
    unsigned f30;
    PGDARCREC* arcs;        // 0x34
};
#pragma pack(pop)
// pogoinline
struct PGDPARTIALINLINEESRECORD {   // PogoDbReadPartialInlinees record: {branch number, count} pairs from +8, -1 ends
    unsigned f00; unsigned key; struct { int branch; int count; } e[1];
};
// pogoinline
#pragma pack(push, 4)
struct PGDS {               // data set, getmem(0x13, 0x58); free list PogoDataSetsFreeList
    PGDS* next;             // 0x00
    CGNODE* cg;             // 0x04
    unsigned id;            // 0x08 inline-path key (-1: none)
    int f0c;
    i64 count;              // 0x10 entry count
    i64* swCounts;          // 0x18 per switch/value slot
    i64* callCounts;        // 0x1c per call site
    unsigned maxStatic;     // 0x20
    int f24;
    i64 liveDyn;            // 0x28 dynamic instructions of the live part
    int liveStatic;         // 0x30 -1 = not computed
    VALUEINFO* values;      // 0x34
    unsigned* probes;       // 0x38 PGD probe counts (i64 pairs)
    u16* linear;            // 0x3c linear-flow inlinees (0-terminated)
    SBV* partial;           // 0x40 partial-inlinee set (kind 0x13)
    FBV* rmdrCalls;         // 0x44 call sites that stay in the remainder (kind 0x13)
    SBV* rmdrParams;        // 0x48 caller parameters the remainder needs
    void* partialInfo;      // 0x4c per remainder entry arc: count (PogoDbWritePartialInlineeEntry)
    unsigned char flags;    // 0x50 bit0 hot, bit1 copy, bit2 split
    char pad51[3];
    int f54;
};
#pragma pack(pop)
// pogocg
struct PGDSAV { unsigned a, b, c, d, e, f; unsigned n; int pad; unsigned ent[1][2]; };
// pogocg
struct PGEDGE { struct PGEDGE* next; CGNODE* node; PGSITE* sites; unsigned char flags; };
// pogocg
struct PGHIST { int f[11]; };
// pogoinline
#pragma pack(push, 4)
struct PGINFO {     // CGNODE + 0x5c: this function's profile data [il.h CGNODE]
    i64 count;              // 0x00 entry count
    PGDS* first;            // 0x08 data set list
    PGDS* last;             // 0x0c
    PGDS* main;             // 0x10 the function's own data set
    unsigned* simple;       // 0x14
    unsigned nCalls;        // 0x18 static call sites
    FBV* deadCalls;         // 0x1c call sites that cannot be taken (also walked by PruneBadPICallSites)
    FBV* inl20;             // 0x20 call sites inside an EH/SEH region
    FBV* inl24;             // 0x24
    FBV* inl28;             // 0x28
    unsigned nSw;           // 0x2c switch / value-probe slots
    unsigned* sw;           // 0x30 {id, kind} per slot (FoldableNum searches it)
    unsigned short nProbes; // 0x34
    unsigned short nVProbes;// 0x36
    void** callees;         // 0x38 callee SSR_FUNC* of each call site
    void* layout;           // 0x3c
    i64 f40;                // 0x40
    SBV** dataAddrParams;   // 0x48 per call site: SBV of the caller parameters whose address is passed (MarkDataAddrParam)
    SBV*** paramMap;        // 0x4c per call site, per callee parameter: SBV of caller parameters (SetParamMapping)
    void* funcRec;          // 0x50
    void* lastFG;           // 0x54
    FGRAPH* fg;             // 0x58 flow graph read from the PGD
    unsigned staticInst;    // 0x5c static instruction count
    i64 liveDyn;            // 0x60
    unsigned rank;          // 0x68
    double pct;             // 0x6c
    int f74_;
    unsigned short flags;   // 0x74 (accessed through PG_FLAGS: the struct is padded)
};
#pragma pack(pop)
// pogoprepass
#pragma pack(push, 4)
struct PGN {
    unsigned short nInstr;  // 0x00
    unsigned short nArcs;   // 0x02
    PGARCREF* arcs;         // 0x04 call/probe records of the block
    void* info;             // 0x08 PROBEINFO* (jcc), VALUEINFO* (switch)
    char f0c[0x18 - 0x0c];
    unsigned kind;          // 0x18 0 jcc, 1, 2 switch, 4 exit-like, 5 entry
    struct BLOCK* target;   // 0x1c switch default
    PGCASE* cases;          // 0x20 switch cases
    unsigned flags;         // 0x24 bit0 first block of an EH region
};
#pragma pack(pop)
// pogoopt
struct PGOCOUNTS { char pad[0x48]; i64 hotThreshold; };
// pogocg
struct PGSITE { struct PGSITE* next; struct INLSAVINGS* inl; unsigned pathval; unsigned short callno; };
// pogopdb
struct PGUENT {
    void*    func;          // 0x00 the database function record (+0x34 symbol key)
    unsigned pad;           // 0x04
    __int64  count;         // 0x08 instruction count
};
// pogo
struct POGOBR {             // branch status / PBI hash node, 0x18 bytes
    struct POGOBR* next; unsigned short id16; unsigned short pad06; int f08; int f0c; unsigned char b10; unsigned char pad11[3]; int f14;
};
// pogo
typedef POGOBR POGOBRANCHINFO;
// pogolayout
struct POGOCOMP {
    union { SYMBOL* sym; struct POGOCOMP* first; };     // 0x00 the procedure, or the first member
    union { int pos; struct POGOCOMP* last; };          // 0x04 position in the chain, or the last member
    int   count;                                        // 0x08 members of a composite
    struct COMPARC* arcs;                               // 0x0c heaviest arc first
    struct POGOCOMP* next;                              // 0x10
    struct POGOCOMP* prev;                              // 0x14
    unsigned short flags;                               // 0x18 1 member, 2 composite
    unsigned short pad;
};
// pogoopt
struct tagPOGOSESEREGION {  // single-entry single-exit region of the flow graph; getmem(7, 0x14) in PogoSbFindSESE [opt.h]
    struct tagPOGOSESEREGION* next; // 0x00
    BLOCK* entry;                   // 0x04
    BLOCK* exit;                    // 0x08
    int nblocks;                    // 0x0c number of blocks on the trace PogoOptSESETrace found
    unsigned flags;                 // 0x10 0x01 loop-free, 0x02 SESE, 0x04 trace covers the whole region, 0x08 skip, 0x10 trace was rebuilt
};
// pogoopt
typedef tagPOGOSESEREGION POGOSESEREGION;
// pogomd
enum POGO_VECTOR_ENUM { POGOVEC_INT = 3, POGOVEC_VALUE = 9 };
// memallo
struct POOLCHUNK { struct POOLCHUNK* next; unsigned size; /* data follows at +8 */ };
// pogolayout
enum PPAFF { PPAFF_0, PPAFF_1, PPAFF_2, PPAFF_3 };
// pogolayout
typedef unsigned long* PPAFFOUT;
// p2pragma
struct PRAGATTR { char* attrs; int f4; };
// p2pragma
struct PRAGNODE {
    int   op;                   // 0x00 p1 opcode: 0x56 once a file name was read (attribute 's')
    unsigned char f04[4];
    short count;                // 0x08 attribute 0x1a: number of entries
    unsigned char f0a[6];
    union {                     // 0x10 the pragma operand
        struct { int lo, hi; } i64;     //      integer (0x14, 0x15, 'l')
        short s16;                      //      0x0e
        char* str;                      //      0xc: counted string copy
        struct { int n; int* keys; short* vals; } *list;    // 0x1a: n keys and n shorts
    } u10;
    unsigned char f18[8];
    union { struct warning_struct* warn; struct FILEENT_* file; } u20;  // 0x20 warning table / file name
    signed char kind;           // 0x24 index into Pragma_attrs
};
// pogo
struct PROBEINFO {          // getmem(0, 0x50); +4 is the probe type enum
    CALLSITE* cs; int type; int id; int callNo; int ty10; unsigned char b14; unsigned char b15; unsigned short fl16; int vprobe;
    char rest[0x50 - 0x20];
};
// pogo
struct PROBELNODE { struct PROBELNODE* next; TUPLE* tup; };
// optdbg
#pragma pack(push, 1)
struct PROC_REC {
    u16 len; u16 type; u32 pParent, pEnd, pNext, cbProc, dbgStart, dbgEnd, typind;   // 0x20
};
#pragma pack(pop)
// pogomd
typedef unsigned PSBP_FLAGS;
// pogomd
struct tagTRACEBLOCK {      // list node of a trace: the blocks in order [opt.h]
    struct tagTRACEBLOCK* next;
    BLOCK* blk;
};
// pogomd
typedef tagTRACEBLOCK TRACEBLOCK;
// pogosb
struct tagPSBP_RANGE {      // a definition (tup) and the stretch of the trace it is moved across
    FUNC* f;                        // 0x00
    TUPLE* startTup;                // 0x04 first tuple scanned (inside the first block)
    TUPLE* tup;                     // 0x08 the instruction being moved
    TRACEBLOCK* node;               // 0x0c trace node of the block holding it
    TRACEBLOCK* end;                // 0x10 last trace node of the range
};
// pogosb
typedef tagPSBP_RANGE PSBP_RANGE;
// pogosb
struct tagPSBP_REWRITE {    // PogoSbRewriteLegal / PogoSbRewriteTupleRange argument record
    TUPLE* start;                   // 0x00 first tuple
    TUPLE* end;                     // 0x04 stop tuple (exclusive)
    TUPLE* srcInstr;                // 0x08 the copy `dst = src`
    TUPLE* srcLeaf;                 // 0x0c the register leaf substituted
    int count;                      // 0x10 number of substitutions
};
// pogosb
typedef tagPSBP_REWRITE PSBP_REWRITE;
// pogosb
struct tagPSBP_WORKLIST {   // PogoSbDefPushWorkList argument (PogoSbPushDefsTrace's locals)
    FUNC* f;                        // 0x00
    BLOCK* blk;                     // 0x04
    TRACEBLOCK* node;               // 0x08
    SBV* avail;                     // 0x0c
    SBV* work;                      // 0x10
    GOPTLIST* cands;                // 0x14 candidate definitions (data = TUPLE*)
};
// pogosb
typedef tagPSBP_WORKLIST PSBP_WORKLIST;
// lur
struct PTERM {          // 0x28 bytes, PtermVector[16] at 0x10d19148 [I]
    SYM*  sym;                  // 0x00 multiplier symbol
    int   f04;
    i64   coef;                 // 0x08
    SYM*  var;                  // 0x10 the variable (key)
    int   f14;
    i64   coef2;                // 0x18
    int   w8, w9;
};
// lur
struct PTERMINDEP {     // the constant part, after PtermVector [I]
    int   indep;                // 0x10d193cc
    i64   c0;                   // 0x10d193d0
    int   d8, dc;
    i64   k;                    // 0x10d193e0 the accumulated constant
    TUPLE* sym;                 // 0x10d193e8 an independent symbol leaf
};
// ptinl
struct PTINLBU {
    SBV*      params;       // 0x00 parameter numbers (bit n = n-th formal) the inlinee needs
    unsigned* weights;      // 0x04 per formal: benefit of a constant/address argument (PtInlBUParamInfo)
    int       cost;         // 0x08 cost of the remainder call (instructions * weight)
    unsigned  mask;         // 0x0c entry count (PtInlCollectBUInfo's third argument)
    i64       count;        // 0x10 summed block count of the entry arcs (PtInlMakeInlineeCopy)
    i64       benefit;      // 0x18 summed benefit over the call sites (PtInlComputeBenefit)
};
// ptinl
struct PTINLSSRLIST { struct PTINLSSRLIST* next; SSR* ssr; };
// optdbg
struct QUEUE_U32 { GBUF b; u32 inl[64]; u32 cap; u32 head; u32 tail; u32 count; };
// reader
enum RDRFUNCTYPE { RDRF_NORMAL = 0, RDRF_1 = 1, RDRF_2 = 2, RDRF_4 = 4 };
// utccom
struct RECYC { int n; void* slot[5]; };
// mdmisc
struct REGATTR { u32 flags; u32 f4, f8, fc; };
// coffemit
struct RELOCNODE { u32 key; COFF_RELOC* reloc; struct RELOCNODE* next; };
// lglobmd
struct RETADDR { char pad[0x10]; SYM* sym; };
// sehgenw
struct RETSTUB { struct RETSTUB* next; TUPLE* tuple; };
// gz
struct RTCFRAMEDESC {
    SSR* ssr;                       // 0x00 the variable
    TUPLE* label;                   // 0x04 its TK_LABEL tuple
    int   isAlloca;                 // 0x08 1: needs an entry in the frame table, cleared by RtcUninitUse
    struct RTCFRAMEDESC* next;      // 0x0c
};
// gz
struct RTCUNINIT { SYM* sym; unsigned idx; struct RTCUNINIT* next; };
// msil
struct RVAMapStruct { struct RVAMapStruct* next; unsigned rva; void* va; int f0c; };
// dbg
struct SB256 { GBUF b; u8 inl[0x100]; u32 size; };
// interf
struct SBVITER32 { SBVNODE* node; unsigned lo, hi; };
// lur
struct SCCNODE { TUPLE* instr; int f04; struct SCCNODE* next; };
// schedmd
struct SCHOPINFO { int latency; int f4; int unit; };
// schedmd
struct SCHUNIT { short cap; short x; short y; short pad; int used; };
// p2symtab
struct SCOPEMAP { SYMLIST* syms; struct SCOPEMAP* next; struct SCOPEMAP* prev; };
// omp
struct SCOPENODE { struct SCOPENODE* next; SSR* ssr; };
// sdsu
struct SDUTMP { struct SDUTMP* next; SYM* sym; };
// coff
struct SECTNODE { struct SECTNODE* next; SYMBOL* seg; };
// mod
struct SEGLIST { struct SEGLIST* next; SSR* ssr; };
// p2symtab
struct SEGNODE { struct SEGNODE* next; SSR* seg; };
// except
struct SEHCALLS { struct SEHCALLS* next; TUPLE* call; };
// sehgenw
struct SEHINFO {         // getmem(0, 0x7c) in new_tryinfo (except.obj); second names are except's (was tagSEHINFO)
    struct SEHINFO* next;       // 0x00 Trylist chain
    int    kind;                // 0x04 0 try, 1 __except, 2 __finally
    union { int f08; int marker; };             // 0x08 except: opcode of the last marker seen (0x2cf try body, 0x2d1 finally, 0x2d3 handler)
    union { int state; int level; };            // 0x0c try level
    union { int f10; int finallyLevel; };       // 0x10 Finallylevel at creation
    union { int parentState; int outerLevel; }; // 0x14 enclosing try level
    union { int handlerState; int enclosingLevel; };    // 0x18 enclosing try-or-handler level
    union { SSR_LABEL* begin; SSR_LABEL* lblFinally; }; // 0x1c
    union { u8 f20[0x30 - 0x20];
            struct { SSR_LABEL* lbl20; SSR_LABEL* lbl24; SSR_LABEL* lblFilter; SSR_LABEL* lblFilterEnd; }; };   // 0x20..0x2c
    union { SSR_LABEL* end; SSR_LABEL* lblEnd; };       // 0x30
    union { u8 f34[0x40 - 0x34];
            struct { SSR_LABEL* lbl34; TUPLE* openTup; void* filterDefs; }; };  // 0x34 handler entry label, OPTRY tuple, filter defs
    u32    flags;               // 0x40
    union { SSR* var; int f44; };               // 0x44 abnormal-termination flag variable
    union { u32 flags48; unsigned handlerKinds; };  // 0x48 bit3: the flag variable is wanted / exit through a goto
    union { u8 f4c[0x54 - 0x4c];
            struct { struct SEHCALLS* finallyCalls; TUPLE* finallyRet; }; };   // 0x4c, 0x50
    union { TUPLE* scopeExit; TUPLE* scopeExit54; };    // 0x54
    union { TUPLE* scopeExit2; TUPLE* scopeExit58; };   // 0x58
    u8     f5c[0x6c - 0x5c];
    SSR*   var6c;               // 0x6c
    TUPLE* tup70;               // 0x70 WVM label tuples (except)
    TUPLE* tup74;               // 0x74
    int    f78;                 // 0x78
};
IL_CHK(SEHINFO_size, sizeof(struct SEHINFO) == 0x7c);
IL_AT(SEHINFO, tup70, 0x70);
IL_AT(SEHINFO, flags, 0x40);
// question
struct SETCCPAT { unsigned short pat; unsigned short swap; };
// interf
struct SETJMPLIST {
    SETJMPLIST* next;       // 0x00 [C]
    SBV*   live;            // 0x04 itfNums live at the setjmp, widened to overlapping equivs; call numbers too [C]
    TUPLE* tup;             // 0x08 the setjmp intrinsic [C]
    PASNODE* pas;           // 0x0c syms it gets as a dst SYMSET (GetFuncSetjmpInterf) [C]
    unsigned pasIndex;      // 0x10 [C]
};
// misc
struct SHRINKLOC { struct SHRINKLOC* next; void* block; int f08; void* edge; void* restoreAt; };
// fpo
struct SHRUNKREGSTRUCT { int start; int end; int sp; int reg; };
// mdmiscw
struct SIGBUF { u8* data; u32 len; u32 cap; };
// optdbg
struct SORTED_LR { GBUF b; LIVERANGE inl[64]; u32 count; };
// globlopt
struct SRREF {
    struct SRREF* next;     // 0x00
    TUPLE* instr;           // 0x04
    TUPLE* dstLeaf;         // 0x08 defs
    TUPLE* srcLeaf;         // 0x0c uses
};
// ssa_core
struct SSABLKLIST { struct BLOCK* block; struct SSABLKLIST* next; };
// ssa_alias
struct SSAHSHNODE {
    struct SSAHSHNODE* next;    // 0x00
    int   no;                   // 0x04 hash number
    union { TUPLE* t; SYM* sym; };  // 0x08
};
// ssa_core
struct SSATUPLIST { struct SSATUPLIST* next; TUPLE* t; };
// ssa_alias
struct SSAUSE { TUPLE** slot; TUPLE* instr; };
// ssa_seh
struct SSAUSENODE { TUPLE* t; struct SSAUSENODE* next; };
// ssa_alias
struct SSAUSEVEC { u32 count; int cap; SSAUSE* uses; };
// sse
struct SSESYMUSE { struct SSESYMUSE* next; int num; u8 flags; };
// interf
struct SSRINIT { int kind; struct SSRINIT* next; u32 key; };
// p2symtab
struct SSRLISTNODE { struct SSRLISTNODE* next; SSR* sym; SSR* other; };
// mod
struct SSRLNODE { struct SSRLNODE* next; SSR* ssr; };
// mod
struct SSRMAP { struct SSRMAP* next; unsigned key; union { SSR* ssr; unsigned l2key; } v; };
// mod
struct SSRREFN { struct SSRREFN* next; unsigned key; };
// mod
struct SSRREFS { struct SSRREFS* next; SSRREFN* refs; SSR* owner; };
// misc
struct SSRTREE {    // ssr tree: a node (children, bv) or a list cell (next, tree) [opt.h]
    union { struct SSRTREE* children; struct SSRTREE* next; SSRTREELIST* kids; /* interf view */ };
    union { SBV* bv; struct SSRTREE* tree; SBV* syms; /* interf view */ };
};
// interf
struct SSRTREELIST { struct SSRTREELIST* next; SSRTREE* tree; };
// sehgenw
struct STATENODE { int state; struct STATENODE* next; };
// interf_stubs
struct STKOVERLAY { int offset, size; SYMLIST* syms; int f0c; struct STKOVERLAY* next; };
// ssapeepscommon
struct STNODE { struct STNODE* next; TUPLE* t; };
// dbg
struct STRTAB {
    GBUF chars; u8 inl[0x1000]; u32 charsSize;          // 0x000 NUL separated strings; charsSize 0x1010 [C]
    GBUF idx; u32 idxInl[0x100]; u32 nstr;              // 0x1014 sorted array of offsets (by strcmp), nstr at 0x1424
};
// misc
typedef SHRINKLOC* SWREC;
// globdf
struct SYMLINK { struct SYMLINK* next; union { int f4; u32 key; /* inline: 8-byte node, getmem(0, 8) */ }; SYM* sym; };
// misc
struct SYMLISTNODE { struct SYMLISTNODE* next; SSR* ssr; };
// globregs
struct SYMVINFO {
    u32   num;                  // 0x00 bit number of the sym in the Grg sets (EnumerateSymbols); 0 = not a candidate
    SBV*  fields;               // 0x04 base sym: SBV of the numbers of all its enregisterable fields (EnumerateSymbols)
    int   nDefs;                // 0x08 defs seen (Enterloads, UndoRegCandidate)
    union {
        LIFETIME*  lives;       // 0x0c ComputeLifetimes: the lifetimes found so far (NewLifetime, SetUpSyms)
        GLOBREG*   g;           //      immediate candidates: their GLOBREG (GrgRewriteImmedAsReg)
    } u0c;
    union {
        TUPLE*     lastDef;     // 0x10 Enterloads: the latest def tuple
        SYM*       prevLive;    //      ComputeLifetimes: previous sym in the live list (SYM.hshIndirNext is next)
    } u10;
    int   curLife;              // 0x14 number of the current lifetime (0 = none live)
};
// outline
struct SYMWALKDATA {
    SYM** sym;              // 0x00 the leaf's symbol slot
    TUPLE* leaf;            // 0x04
    TUPLE* instr;           // 0x08
    int   isDst;            // 0x0c the leaf is the instruction's destination
};
// outline
typedef void (__fastcall *SYMWALKFN)(SYMWALKDATA*);
// sizeopt
typedef TUPLE* (__fastcall *SZOREPLFN)(TUPLE* instr, TUPLE* old, TUPLE* nw);
// sizeopt
struct SZPVP { struct SZPVP* next; TUPLE* tup; TUPLE* probe; int id; };
// optdbg
struct SymSetIterator { u32 pos; SymSet* set; };
// msil
struct TARGETFIXUPLIST { struct TARGETFIXUPLIST* next; TUPLE* temps; unsigned offset; };
// lowerw
struct TCF { void* rec; int kind; struct TCF* next; };
// stack
struct TEMPLIST { struct TEMPLIST* next; SYM* sym; };
// cgintrin
struct TINTRIN2 { TINSTR x; u16 intrin; u16 f32; u16 w34; u16 w36; int f38, f3c; };
// utccom
struct TKHASHNODE { unsigned long long tk; void* val; struct TKHASHNODE* next; };
// coff
struct TOKREC {
    unsigned f00, f04, f08;
    unsigned symid;                 // 0x0c COFF symbol index of the token's definition
    unsigned token;                 // 0x10 metadata token (high byte = table)
    unsigned char kind;             // 0x14 6 = method ref
};
// pogoopt
struct tagTRACE {           // a trace of blocks; getmem(7, 0x20) in PogoOptFormTracesCoreImpact / PogoOptSESETrace [opt.h]
    struct tagTRACE* next;          // 0x00
    tagTRACEBLOCK* first;           // 0x04 first node
    tagTRACEBLOCK* last;            // 0x08 last node
    int f0c;
    i64 weight;                     // 0x10 PogoOptReorderTracesImpactAffinityMod: weight of the arcs from placed traces
    unsigned flags;                 // 0x18 bit0 dead, bit1 placed
    int f1c;
};
// pogomd
typedef tagTRACE TRACE;
// sehgenw
struct TRYNODE { struct TRYNODE* next; TUPLE* tuple; };
// pogo
struct TRYREC { struct TRYREC* next; int type; TUPLE* tuple; SSR_LABEL* label; };
// sehgenw
struct TRYSTK { TUPLE* tuple; TUPLE* catchT; struct TRYSTK* next; };
// wpabu
struct TUPLIST { struct TUPLIST* next; TUPLE* t; };
// reader
struct TUPSTACK {
    struct TUPSTACK* next;      // 0x00 stack link (free list link while recycled)
    TUPLE* head;                // 0x04 OPBLOCK marker, list head
    TUPLE* tail;                // 0x08 last tuple = the value
    u8     flags;               // 0x0c 1 pending cond-code, 2 inverted, 4 bit-field access, 0x20 no-effect tree, 0x40 op=, 0x80 folded
    u8     pad0d[3];
    TUPLE* freeList;            // 0x10 tuples freed with the entry
    struct TUPSTACK* pre;       // 0x14 hoisted pre-list of entries
    struct TUPSTACK* post;      // 0x18 post-list of entries
};
// fpreg
struct UNDOINFO {           // a copy sunk by InsertColoredLifetimeEndSplit, to put back when W is split anyway
    TUPLE* from;                    // 0x00 first tuple whose depth was raised (P)
    TUPLE* to;                      // 0x04 last one
    TUPLE* copy;                    // 0x08 the moved copy; 0 = nothing sunk
};
// interf
struct USERSCOPELIST { USERSCOPELIST* next; SSR* ssr; };
// interf
struct USERSCOPESTACK {
    USERSCOPELIST* syms;    // 0x00 the scope's SSRs (the OPBLKSTART operand) [C]
    USERSCOPESTACK* next;   // 0x04 enclosing scope [C]
};
// dbg
typedef DebugSSectionWriter V6DebugSSectionWriter;
// dbg
typedef DebugSSectionWriter V7DebugSSectionWriter;
// pogoprepass
#pragma pack(push, 4)
struct VALUEINFO {
    CALLSITE* cs;           // 0x00
    int type;               // 0x04 0x15
    int id;                 // 0x08
    int f0c;
    unsigned* cnt;          // 0x10 -> number of values
    i64** vals;             // 0x14 -> array of values (key)
    i64** cnts;             // 0x18 -> array of counts
    void* f1c;              // 0x1c
    int cap;                // 0x20 4 (switch info: 2)
    unsigned f24;           // 0x24 bit 0: set from the PGD record's flag
    char rest[0x50 - 0x28];
};
#pragma pack(pop)
// p2symtab
struct VIRTSECT { VSPARENT* parent; u8 f04[0x10]; u32 flags; u32 f18; int checksum; };
// p2symtab
struct VSPARENT { u8 pad[0xc]; void* ifile; };
// lglobopt
struct VTENT { int f0; int refs; TUPLE* def; };
// error
struct WARNENT { short code; short level; };
// fgweight
struct WGEXITARC { struct WGEXITARC* next; ARC* arc; int last; };
// fgweight
struct WGEXITS { struct WGEXITS* next; LOOP* loop; WGEXITARC* list; };
// wpautl
struct WPACALLREC { struct WPACALLREC* next; TUPLE* call; };
// wpabu
#pragma pack(push, 1)
struct WPACG {
    struct WPACG* next;         // 0x00
    SSR_FUNC* entry;            // 0x04
    int   f08;
    struct CGEDGE* edges;       // 0x0c il.h says callees; the WPA *Caller functions walk it as the callers [I]
    void* callers10;            // 0x10
    char  f14[0x28 - 0x14];
    void* sideEff;              // 0x28 getmem(4, 0x18) for functions without a complete summary (WpaBottomUpExit)
    int   f2c;
    struct WPARANGEPARAMINFO* ranges;   // 0x30 WpaBUCompressRangeInfo result
    int   f34;
    SBV*  almostRestrict;       // 0x38 bit n = parameter n is almost-restrict (WpaBUCollectAlmostRestrictParams)
    char  f3c[0x50 - 0x3c];
    SBV*  refSet;               // 0x50 globals this function (and callees) reads
    SBV*  modSet;               // 0x54 globals it writes
    char  f58[8];
    SSR*  pagedSeg;             // 0x60 code segment SSR all callers agree on; 0 none seen, -1 conflict
    char  f64[0x70 - 0x64];
    u8    wf70;                 // 0x70 0x03 conservative, 0x04 unknown side effects, 0x10 unoptimized caller,
                                //      0x60 precision (2 bits), 0x80 caller initialises the /GS cookie
    u8    wf71;                 // 0x71 bit0 calls alloca
    u32   pragstat;             // 0x72
    char  f76[0xb3 - 0x76];
    u32   flags;                // 0xb3 0x400 inlined partially (PGO), 0x800 FUNC.flags bit 1
};
#pragma pack(pop)
// wpautl
struct WPAFORMALREC { struct WPAFORMALREC* next; SYM* sym; u8 pos; };
// wpautl
struct WPARANGEDESC {                       // 0x30 bytes, getmem(pool 0x11 / 7 / 4, 0x30)
    struct WPARANGEDESC* next;                      // 0x00
    u32   pad04;
    u8    kind;                                     // 0x08
    u8    pad09[7];
    union { i64 ival; u32* fval; SSR* ssr; } low;   // 0x10
    u8    kind2;                                    // 0x18
    u8    pad19[7];
    union { i64 ival; u32* fval; SSR* ssr; } high;  // 0x20
    u8    cc;                                       // 0x28
    u8    flags;                                    // 0x29
    u8    pad2a[6];
};
// wpabu
struct WPARANGEENTRY { u8 used; u8 pad[3]; WPARANGEDESC* ranges; };
// wpatd
struct WPARANGEPARAMINFO {                  // 8 bytes; CGNODE+0x30 array terminated by pos == 0
    u8    pos;                                      // 0x00
    u8    pad01[3];
    struct WPARANGEDESC* list;                      // 0x04
};
// wpabu
struct WPASUM { void* f0; SBV* bv; };
// wpatd
struct WPASUMMARY { int f00; SBV* bv; };
// wpabu
struct WPASYM {
    SSR*  ssr;  u8 kind, fl5, fl6, fl7;
    struct WPASYM* base;        // 0x08
    struct WPASYM* equivNext;   // 0x0c
    TY    ty;   u16 f12;
    TUPLE* defTup;              // 0x14 SYM.def
    char  f18[0x34 - 0x18];
    TUPLE* wdef;                // 0x34 the only def tuple seen (0 = none yet)
    TUPLE* wuse;                // 0x38 the only use tuple seen
    u32   f3c;
    u32   wflags;               // 0x40 1 = more than one def, 2 = more than one use, 3 = restrict-ish, 8 = not restrict
    char  f44[0x60 - 0x44];
};
// warn
struct WRNPOOL { struct WRNPOOL* next; SYM* end; int f08; SYM slots[1]; };
// warn
struct WRNSYMLIST { struct WRNSYMLIST* next; SYM* sym; };
// mdmiscw
typedef SYM WVMCAND;
// codew
struct WVMEH { void* a; void* b; void* c; int kind; struct WVMEH* next; };
// mdmiscw
struct WVMFUNCFLAGSSTATE { int wvmFlag, canCompile, mapSsrEntrys, mgdTypesUsed, appDomainVarUsed,
    alignedTypesUsed, nonNativePtrUsed, unsupportedCode; };
// mdmiscw
struct WVMLIFE { struct WVMLIFE* next; SBV* bv; };
// mdmiscw
struct WVMNODE { struct WVMNODE* next; u32 flags; int id; };
// mdmiscw
struct WVMOVERLAY { struct WVMOVERLAY* next; SYM* head; SYM* rep; SBV* live; };
// lowerw
struct WVMREFENT { int op; u8 b[8]; };
// mdmiscw
struct WVMRPBLK { SBV *use, *liveIn, *def, *liveOut, *gen, *kill, *x18; };
// codew
struct WVMSHORTMAP { int opcode; int shortOpcode; WVMSHORTPAIR* pairs; };
// codew
struct WVMSHORTPAIR { int opcode; int value; };
// mdmiscw
struct WVMSIGCACHE { struct WVMSIGCACHE* next; unsigned key; CORSIG* sig; };
// mdmiscw
struct WVMSIGHASH { struct WVMSIGHASH* next; unsigned token; unsigned len; u8 data[1]; };
// mdmiscw
struct WVMTOKENENT { struct WVMTOKENENT* next; SYM* sym; unsigned token; };
// mdmiscw
struct WVMUNDOINFO {                                                      // 0x30 bytes, hangs off SYM+0x34
    struct WVMUNDOINFO* next; u32 f04; TUPLE* def; union { u32 f0c; BLOCK* blk0c; }; BLOCK* f10; WVMNODE* f14; WVMNODE* f18;
    int uses; int addrUses; u32 pos; u32 lastUse; u32 flags;
    struct WVMUNDOINFO* link; };
// lower
struct XMMCHAINSTK {    // [lower.h]: LoAddXmmChainStack list node
    TUPLE* a; TUPLE* b; TUPLE* c; struct XMMCHAINSTK* next;
};
// sse
struct XNODE { struct XNODE* next; TUPLE* t; };
#ifndef _WINDOWS_   // windows.h (included before c2.h) defines _GUID and _cpinfo
// imeta
struct _GUID { unsigned long Data1; unsigned short Data2, Data3; unsigned char Data4[8]; };
// ltcg
struct _cpinfo { unsigned MaxCharSize; unsigned char DefaultChar[2]; unsigned char LeadByte[12]; };
#endif
// sizemd
struct casenode_st {
    struct casenode_st* next;       // 0x00
    struct casenode_st* prev;       // 0x04
    i64 lo;                         // 0x08 first value of the case
    i64 hi;                         // 0x10 last value of a range case
    union {
    TUPLE* target;                  // 0x18 label tuple the case jumps to
    TUPLE* label;                   // 0x18 switch/ptinl name (head: the default / selector tuple)
    };
    int f1c;
    union { i64 f20; i64 before; i64 pgo20; };  // 0x20 pogovalop: summed count of the nodes before this one
    union { i64 f28; i64 count; };              // 0x28 profile count of this range
    union { i64 f30; i64 after; i64 pgo30; };   // 0x30 pogovalop: count left after this node
    union { i64 f38; i64 afterND; i64 cum; };   // 0x38 pogovalop: same without default nodes; switch: cumulative count
    union {
    struct {
    int valIdx;                     // 0x40 value index read from the profile (2 * node number, odd = gap node)
    unsigned flags;                 // 0x44 0x01 default-like node, 0x02 lower bound from the previous node, 0x04 upper from the next
    };
    i64 pgo40;                      // 0x40 switch's view
    };
};
IL_CHK(casenode_st, sizeof(struct casenode_st) == 0x48);
// lower
struct force_action {   // [il.h or regalloc.h]: what LoLegalTuple wants forced for an instruction's operands
    u32 action;
    u32 reg;
    u32 reg2;
    u32 regs[3];
};
// misc
struct hashtab { int heap; unsigned nbuckets; unsigned long (__fastcall* hash)(unsigned long); HASHENT** buckets; };
// coff
// packed, 0x1e bytes (the INITIL record, getmem(4, 0x1e)): coff_initrec reads dwords at 0x0e, 0x12 and 0x1a
#pragma pack(push, 1)
struct initil {
    int kind;                       // 0x00 IK_* below
    union { int f04; INITITEM* items; };  // 0x04 list (top-level record): the item chain
    int len;                        // 0x08 IK_BYTES/IK_FILL: type size class (5 float, 6 raw bytes...); IK_ALIGN: alignment;
                                    //      IK_SPACE: byte count; IK_ADDR: symbol key; IK_RELOC: key
    union {
        struct {
            unsigned short size;    // 0x0c bytes per element (1,2,4,8,10) or the raw byte count
            union {
                union {
                    unsigned char b[10];    // 0x0e inline value
                    struct { unsigned lo, hi; } d;
                    unsigned char* ptr;     // raw bytes when len == 6
                } v;                        // 0x0e (unaligned)
                struct { unsigned short v0e_; signed char asize; };   // 0x10 IK_ADDR: pointer size in bytes (4..8)
                struct { unsigned short v0e__; unsigned key; };       // 0x10 top-level record: key of the symbol (list)
            };
        };
        long size32;                // 0x0c dword view: top-level total size (LiPrintInitSym), IK_ADDR addend
    };
    char pad18[2];
    int count;                      // 0x1a IK_ARRAY repeat count
};
#pragma pack(pop)
IL_CHK(initil, sizeof(struct initil) == 0x1e);
// lur
enum lurClassTag { LURCLS_NONE = 0 };
// mulshift
struct msnode {
    struct msnode* prev;    // 0x00 the node this one is built from (0 = no sequence found yet)
    int   val;              // 0x04 the multiplier
    unsigned cost;          // 0x08 estimated cost (500 = unsearched)
    MulOp op;               // 0x0c how it is built from prev
    struct msnode* next;    // 0x10 bucket chain
};
// reader
enum p1opcodes_e { P1_DUMMY };
// mulshift
struct smag { int m; int s; };
// imeta
struct tagCILMETASCOPE {
    int f00, f04, f08;
    unsigned f0c, f10;            // [I] scratch while IMetaOpenImportedScope runs: count, enum handle
    IMPNODE* others;              // 0x14 further imports of the same assembly
    void* import;                 // 0x18 IMetaDataImport2*
    void* emit;                   // 0x1c IMetaDataEmit2*
    void* asmimport;              // 0x20 IMetaDataAssemblyImport*
    void* asmemit;                // 0x24 IMetaDataAssemblyEmit*
    void* symreader;              // 0x28 ISymUnmanagedReader*
    unsigned mscorlib;            // 0x2c assemblyref token of mscorlib (0 = not yet created)
    unsigned char flags;          // 0x30 bit0: emit scope (opened for update)
    unsigned char pad31[3];
};
// imeta
struct tagASSEMBLYLIST {  // il.h: one referenced assembly (0x4c bytes), AssemblyList chain
    union { void* f00; char* name8; };  // 0x00 UTF-8 name as given to CoffAddAssembly (coff)
    wchar_t* name;                // 0x04 display name (strong name text)
    union { wchar_t* path; unsigned short* wname; };  // 0x08 name8 widened to UTF-16 (coff)
    unsigned token;               // 0x0c assembly(ref) token it was created for
    CILMETASCOPE scope;           // 0x10 .. 0x44
    union { int alias; int f44; };  // 0x44 1 = copy made by IMetaFindAssemblyByWeakName (do not release)
    struct tagASSEMBLYLIST* next; // 0x48
};
// imeta
struct tagASSEMBLYMETADATA { unsigned short major, minor, build, revision; wchar_t* locale; unsigned cbLocale;
    unsigned long* proc; unsigned nProc; void* os; unsigned nOS; };
// imeta
struct tagCOMEHCLAUSE { unsigned flags, tryOff, tryLen, handlerOff, handlerLen, token; };
// imeta
struct tagCOMEHMARK { unsigned offset, kind, extra; };
// imeta
struct tagCORSIG { unsigned len; unsigned char data[1]; };
// imeta
struct tagCORSIGBUILDER { unsigned char* buf; unsigned used; unsigned cap; };
// imeta
struct tagCSTREAM { void** vtbl; void* write; int refs; int f0c; };
// ltcg
struct tagDIFFSIZE { struct tagDIFFSIZE* next; SSR* a; SSR* b; };
// fgopt
struct tagFGDAGGRAPH {  // 0x40 bytes; GRAPH (heap 7, node 0x44, edge 0x18) + merge state [C sizes]
    GRAPH g;                    // 0x00 g.post_first / g.dfo_first are the head/tail of the ready list (via
                                //      DAGNODE.n.post_next / n.u14.dfo_next) [C]
    u32   f24, f28, f2c, f30, f34;
    TUPLE* anchor;              // 0x38 last tuple moved out: the next one goes before it [C]
    u8    moved;                // 0x3c bit0: a user label was moved while merging [C]
    u8    pad3d[3];
};
// ltcg
struct tagFILEMAPLIST {         // p2malloc(0x18): one mapped IL file (an .obj or a PCH)
    struct tagFILEMAPLIST* next;        // 0x00 MRU list (head = _FileMapList)
    struct tagFILEMAPLIST* prev;        // 0x04
    unsigned short* name;               // 0x08 p2malloc'd copy of the wide file name
    void* mapped;                       // 0x0c FMapFile view, 0 = unmapped
    unsigned size;                      // 0x10 size of the view
    unsigned id : 24;                   // 0x14 _mapCtr id (compared in ModGetILMap)
    unsigned pch : 1;                   //      0x1000000: a PCH file (kept at the tail of the list)
};
// imeta
struct tagILDECODER {      // il.h: COR_ILMETHOD_DECODER (28 bytes)
    unsigned char flagsLo; unsigned char flagsHi;  // 0x00: flags / header size<<4
    unsigned short maxStack;       // 0x02
    unsigned codeSize;             // 0x04
    unsigned localVarSigTok;       // 0x08
    const unsigned char* code;     // 0x0c
    int f10;
    const unsigned char* ehSect;   // 0x14
    const unsigned char* moreSect; // 0x18
};
// ilpdb
struct tagILPDB {
    void* pdb;                  // 0x00 mspdb80 PDB*
    unsigned short* name;       // 0x04 the PDB's file name (for messages)
};
// imeta
struct tagIMPNODE {       // il.h: list of the extra import interfaces of an assembly scope (getmem(0x1b, 0x10))
    void* import;                 // 0x00 IMetaDataImport2*
    int f04;
    wchar_t* name;                // 0x08 scope name (UTF-16)
    struct tagIMPNODE* next;      // 0x0c
};
// ltcg
struct tagOBJMAPLIST {          // getmem(4, 0xd0): the IL sections of one object, 8 kinds (ILKIND)
    struct tagOBJMAPLIST* next;         // 0x00 MRU list (head = _ObjMapList)
    struct tagOBJMAPLIST* prev;         // 0x04
    char* mapped[8];                    // 0x0c address of section k in memory (0 = not mapped)
    char* base[8];                      // 0x2c start of the FMapFile view of section k
    unsigned size[8];                   // 0x4c section sizes
    unsigned offset[8];                 // 0x6c offsets of the sections in the file
    unsigned viewSize[8];               // 0x8c bytes counted in _mappedILSize
    int index[8];                       // 0xac which section's view covers k (-1 = none)
    tagFILEMAPLIST* file;               // 0xcc
};
// pogovalop
struct tagPOGOVALUEPROBE {
    struct tagPOGOVALUEPROBE* next;     // 0x00
    TUPLE* tup;                         // 0x04 switch: tuple the switch was inserted after (its ->next is the switch); value probe: the tuple
    TUPLE* probe;                       // 0x08 PogoSwMarkSwitch: the OPPROBE placed before the switch
    int id;                             // 0x0c slot in the call site's value-count table
    int off;                            // 0x10 byte offset in the counter area
    CASENODE* cases;                    // 0x14 cases (first = default)
    CASENODE* annot;                    // 0x18 per-case copies pointing at the probes (PogoFlag 1)
    CASENODE* annotCur;                 // 0x1c
    void* jt;                           // 0x20 PogoFlag 1: jump-table record {n:+4 u16, flags:+6, values:+8}
    int noPgo;                          // 0x24 1: switch has no cases besides the default
    int isSwitch;                       // 0x28
};
// pogomd
struct tagPOGOVALUETEMPLATE { int size; int f04; };
// pogovalop
struct tagPROBEINFO {
    CALLSITE* cs;                   // 0x00
    int type;                       // 0x04 0x15 value profile, 5 switch-case probe, 9 switch probe, 0x0c dead switch, 0x12 vcall check
    int id;                         // 0x08
    int f0c;
    unsigned* nvals;                // 0x10 [set] entry count (getmem(0, 4 * sets))
    i64** vals;                     // 0x14 [set] -> values (PogoFlag 2)
    i64** cnts;                     // 0x18 [set] -> counts (PogoFlag 2)   (switch probes: +0x18 is the owning value probe)
    i64* total;                     // 0x1c [set] total count (PogoFlag 2)
    int nsets;                      // 0x20 set count (from the PGD flags >> 26 & 15)
    int f24;
    union {
        CASENODE* cases;            // 0x28 switch: the case chain
        struct { int bestSet, bestIdx; } best;   // 0x28/0x2c value op: set and index of the most frequent value
    } u28;
    i64 w30;                        // 0x30 switch: count left without the default; value op: dominance in 1e8 units
    char rest[0x50 - 0x38];
};
// except
struct tagSEHINFO {         // one __try / __except / __finally; getmem(0, 0x7c) in new_tryinfo [opt.h, interf.h ITFTRYREC]
    struct tagSEHINFO* next;        // 0x00 Trylist chain
    int    kind;                    // 0x04 0 try, 1 __except, 2 __finally
    int    state;                   // 0x08 opcode of the last marker seen (0x2cf try body, 0x2d1 finally, 0x2d3 handler)
    int    level;                   // 0x0c try level (Trylevel at creation; 0 when it is the default level)
    int    finallyLevel;            // 0x10 Finallylevel at creation
    int    outerLevel;              // 0x14 level of the enclosing try that is not a __finally-in-progress
    int    enclosingLevel;          // 0x18 level of the immediately enclosing try
    SSR_LABEL* lblFinally;          // 0x1c label the exception handler / finally starts at
    SSR_LABEL* lbl20;               // 0x20 label (OPFINALLYEND side)
    SSR_LABEL* lbl24;               // 0x24 __finally: the local-unwind label
    SSR_LABEL* lblFilter;           // 0x28 __except: label of the filter
    SSR_LABEL* lblFilterEnd;        // 0x2c label at the end of the filter
    SSR_LABEL* lblEnd;              // 0x30 label after the whole construct
    SSR_LABEL* lbl34;               // 0x34 label the handler entry jumps to
    TUPLE* openTup;                 // 0x38 the OPTRY tuple
    void*  filterDefs;              // 0x3c 16 buckets of filter-defined variables (SehSymAddFilterDef), 0x40 bytes
    unsigned flags;                 // 0x40 bit0 handler seen, bit1 jumped out of, bit2 in filter, bit3 in finally/handler
    int    f44;
    unsigned handlerKinds;          // 0x48 bit3 exit through a goto, bit0/1 return, bit4 ...
    struct SEHCALLS* finallyCalls;  // 0x4c OPFINALLYCALL tuples that call this finally
    TUPLE* finallyRet;              // 0x50 the OPFINALLYRET jump
    TUPLE* scopeExit54;             // 0x54 ExceptMakeScopeExit result (WVM)
    TUPLE* scopeExit58;             // 0x58
    int    f5c[(0x70 - 0x5c) / 4];
    TUPLE* tup70;                   // 0x70 WVM label tuples
    TUPLE* tup74;                   // 0x74
    int    f78;
};
// mulshift
struct umag { unsigned m; int add; int s; };
// pogofg
typedef unsigned char undefined;
// pogofg
typedef unsigned char undefined1;
// pogofg
typedef unsigned short undefined2;
// pogofg
typedef unsigned undefined4;
// pogofg
typedef unsigned __int64 undefined8;

#ifdef __cplusplus
}
#endif
#endif
