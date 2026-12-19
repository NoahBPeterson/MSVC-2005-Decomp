// c2.dll pogofg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogofg.obj): profile-guided optimization on the
// flow graph. Writes the final flow graph to the PGD database (PogoFgWriteFinalFG), gathers probe counts into
// block/arc counts (GatherCounts), propagates and repairs them (PropagateCounts, FixInfiniteLoops), derives branch
// probabilities (GenProbabilities), scales counts for inlined regions (ScaleRegion) and fixes the flow graph after
// tuple edits (SplitBlock, MergeBlock, FixRedirectedCompare, FixJccToJcc, FixMerge, TRE).
// First draft (see pogofg.md): the functions follow the Ghidra decompilation closely (raw field offsets via the
// shorthands below); each carries its VA. Block/arc/tuple field offsets are documented in il.h.
#include "c2.h"
#include <stdlib.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003)
#define ICE_FILE C2_SRCDIR L"pogofg.c"

#define bool unsigned char
#define false 0
#define true 1
#define CARRY4(a, b) ((unsigned)((unsigned)(a) + (unsigned)(b)) < (unsigned)(a))
#define CONCAT44(h, l) ((((unsigned __int64)(unsigned)(h)) << 32) | (unsigned)(l))
#define MUL4(al, ah, bl, bh) ((unsigned __int64)((__int64)CONCAT44(ah, al) * (__int64)CONCAT44(bh, bl)))
#define MUL3(al, ah, b) ((unsigned __int64)((__int64)CONCAT44(ah, al) * (__int64)(b)))
#define DIV3(n, dl, dh) ((__int64)((__int64)(n) / (__int64)CONCAT44(dh, dl)))
#define DIV4(nl, nh, dl, dh) ((__int64)((__int64)CONCAT44(nh, nl) / (__int64)CONCAT44(dh, dl)))

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define PREV(t)     ((t)->u.ins.prev)
// conditional branch: has a cc-setter list, or opcode 0x2c6, or one of the WVM conditional jumps (fgopt.c IS_CBRANCH)
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || OPC(b) == 0x2c6 \
    || (OPC(b) > 0x315 && OPC(b) < 0x477 && OPC(b) != 0x381 && OPC(b) != 0x399 && OPC(b) != 0x408 && OPC(b) != 0x409))

// the pass that expands try/scope gotos is wanted for WVM code with SEH or EH
#define SCOPEFLOW(f) ((Wvm_flag || FWvmManagedNative) && (((f)->entry->flags & 0x1000) || ((f)->flags & 0x140000)))
#define CURCS ((CALLSITE*)PogoCurCallSite)

struct tagPOGOCOUNTBUCKET { i64 count; int n; struct tagPOGOCOUNTBUCKET* next; };

static __int64 PogoFgDynInstrDelta_dynBefore;     // 0x10d0fea8 file-static: dynamic count at the first call, printed on the second [stays in pogofg.c]


// 0x10ca22e0 
long __fastcall PogoFgComputeChecksumHelper(long seed, TUPLE* tup)
{
  int iVar1;
  unsigned uVar2;
  unsigned param_1 = (unsigned)seed; unsigned *param_2 = (unsigned*)tup;
  
  for (; param_2 != (unsigned *)0x0; param_2 = (unsigned *)*param_2) {
    uVar2 = param_1;
    iVar1 = PogoTupNeedsSimpleProbe((TUPLE*)param_2);
    if ((((iVar1 != 0) || (iVar1 = PogoTupNeedsValueProbe((TUPLE*)param_2), iVar1 != 0)) ||
        ((*(char *)(param_2 + 2) == '\x1b' && (*(char *)(param_2[9] + 0x31) != '\x1f')))) ||
       ((iVar1 = param_2[1], iVar1 == 0x2db || (iVar1 == 0x2dd)))) {
      iVar1 = param_2[1];
      uVar2 = (param_1 << 5 | param_1 >> 0x1b) ^ (unsigned)*(unsigned char *)(param_2 + 2);
      if ((*(int *)((char *)param_2 + 4) == 0x2be) && (param_2[10] != 0)) {
        uVar2 = (uVar2 << 5 | uVar2 >> 0x1b) ^
                (unsigned)(*(char *)(param_2[10] + 8) == '\x04');
      }
    }
    if (iVar1 == 0x2db) {
      uVar2 = PogoFgComputeChecksumHelper(uVar2,*(unsigned *)param_2[0xc]);
    }
    param_1 = uVar2;
  }
  return param_1;
}

// 0x10ca2370 
int __fastcall PogoReadFG(FUNC* f)
{
  int iVar1;
  int iVar2;
  int unaff_ESI = (int)f;
  
  iVar1 = PogoDbReadFunctionChecksum(PogoFuncRec);
  iVar2 = *(int *)(unaff_ESI + 0xc0);
  if (iVar2 == 0) {
    iVar2 = PogoFgComputeChecksumHelper(0,*(unsigned *)(**(int **)(unaff_ESI + 8) + 0x1c));
    if (iVar2 == 0) {
      iVar2 = -1;
    }
    *(int *)(unaff_ESI + 0xc0) = iVar2;
  }
  return iVar1 == iVar2;
}

// 0x10ca23b0 
void __fastcall PogoFgWriteFinalFG(FUNC* f)
{
  unsigned char bVar1;
  char cVar2;
  unsigned short uVar3;
  int *piVar4;
  unsigned uVar5;
  int iVar6;
  int iVar7;
  bool bVar8;
  bool bVar9;
  bool bVar10;
  unsigned short uVar11;
  unsigned short uVar12;
  int *piVar13;
  int *piVar14;
  unsigned *puVar15;
  char *pcVar16;
  unsigned uVar17;
  unsigned short uVar18;
  int *piVar19;
  int iVar20;
  int iVar21;
  unsigned __int64 uVar22;
  unsigned uVar23;
  unsigned uVar24;
  unsigned uVar25;
  int iStack_44;
  int *piStack_40;
  int *piStack_3c;
  int iStack_30;
  int iStack_24;
  int iStack_20;
  int iStack_18;
  int iStack_14;
  int *param_3 = (int*)f;
  
  if ((*(unsigned *)(*param_3 + 0x20) & 0x1000) == 0) {
    if ((Wvm_flag == 0) && (FWvmManagedNative == 0)) goto LAB_10ca23fa;
    uVar5 = param_3[0x2b] & 0x140000;
LAB_10ca23f2:
    if (uVar5 == 0) goto LAB_10ca23fa;
  }
  else {
    uVar5 = FWvmManagedNative;
    if (Wvm_flag == 0) goto LAB_10ca23f2;
  }
  FgFixScopeGotoFlow(f);
LAB_10ca23fa:
  PogoFgPrepFinalFG(f);
  PogoDbWriteFlowGraphStart();
  piStack_40 = (int *)**(int **)param_3[2];
  iVar21 = piStack_40[0x5e];
  while (iVar21 == -3) {
    piStack_40 = (int *)*piStack_40;
    iVar21 = piStack_40[0x5e];
  }
  uVar18 = 0;
  iStack_18 = 0;
  iStack_14 = 0;
  if (piStack_40 != (int *)((unsigned *)param_3[2])[1]) {
    do {
      piVar19 = (int *)*piStack_40;
      iVar20 = 0;
      iVar21 = 0;
      iStack_24 = 0;
      iStack_30 = 0;
      iStack_44 = 0;
      bVar9 = false;
      bVar8 = false;
      iStack_20 = 0;
      piStack_3c = (int *)0x0;
      bVar10 = false;
      uVar11 = 0xffff;
      uVar12 = 0;
      piVar13 = piVar19;
      piVar14 = (int *)*piVar19;
      while ((piVar14 != (int *)0x0 && (piVar13[0x5e] < -1))) {
        piVar13 = piVar14;
        piVar14 = (int *)*piVar14;
      }
      if (piVar19[0x5e] != -3) {
        piVar19 = piVar13;
      }
      piVar14 = (int *)piStack_40[7];
      if (piVar14 == (int *)**(int **)(piVar19[7] + 0x10)) {
LAB_10ca262b:
        iVar20 = *(int *)(piStack_40[8] + 0x10);
        uVar5 = *(unsigned *)(iVar20 + 4);
        if ((uVar5 != 0x2c9) &&
           (((((*(char *)(iVar20 + 8) != '\x12' || (*(int *)(iVar20 + 0x30) != 0)) ||
              (uVar5 == 0x2c6)) ||
             (((0x315 < uVar5 && (uVar5 < 0x477)) &&
              (((uVar5 != 0x381 && ((uVar5 != 0x399 && (uVar5 != 0x408)))) && (uVar5 != 0x409))))))
            || (((*(char *)(*(int *)(iVar20 + 0x28) + 8) == '\x04' &&
                 (iVar20 = *(int *)(*(int *)(iVar20 + 0x28) + 0x18),
                 *(char *)(iVar20 + 0x30) == '\x03')) && (*(int *)(iVar20 + 0x33) != 0)))))) {
LAB_10ca26a0:
          if (uVar11 == 0xffff) {
            uVar12 = uVar18;
            uVar11 = uVar18;
          }
          if (bVar8) {
            iStack_44 = iStack_44 - iVar21;
            iVar20 = PogoProbeFlavor(f);
            if (0 < iVar21 - *(int *)(PogoProbeFlavorInstInstr + iVar20 * 8)) {
              iStack_14 = iStack_14 + (iVar21 - *(int *)(PogoProbeFlavorInstInstr + iVar20 * 8));
            }
          }
          if (bVar9) {
            iStack_44 = iStack_44 - iStack_24;
            iVar20 = PogoProbeFlavor(f);
            iVar21 = iStack_24 - *(int *)(DAT_10cd856c + iVar20 * 8);
            if ((0 < iVar21) && (iStack_18 <= iVar21)) {
              iStack_18 = iVar21;
            }
          }
          PogoDbWriteFlowGraphNode(piStack_40[0x5e],uVar11,uVar12,iStack_44,iStack_20,0);
          if (((int)piStack_3c) == 0) {
LAB_10ca286c:
            iVar21 = *(int *)(*(int *)(*(int *)(iStack_20 + 4) + 0x20) + 0x10);
            iVar20 = iVar21;
            if (SdsuIsValid == 0) {
              for (; (*(char *)(iVar20 + 8) == '\x17' || (*(int *)(iVar20 + 4) == 0xa9));
                  iVar20 = *(int *)(iVar20 + 0x10)) {
              }
              if (*(char *)(iVar20 + 8) != '\x10') {
                iVar20 = iVar21;
              }
            }
            bVar1 = *(unsigned char *)(iVar20 + 9);
            while ((((bVar1 & 1) == 0 && (*(char *)(iVar20 + 8) != '\x1b')) &&
                   (*(char *)(iVar20 + 8) != '\x1a'))) {
              iVar20 = *(int *)(iVar20 + 0x10);
              bVar1 = *(unsigned char *)(iVar20 + 9);
            }
            cVar2 = *(char *)(iVar20 + 8);
            if ((cVar2 == '\x12') &&
               ((((*(int *)(iVar20 + 0x30) != 0 || (uVar5 = *(unsigned *)(iVar20 + 4), uVar5 == 0x2c6))
                 || (((0x315 < uVar5 && ((uVar5 < 0x477 && (uVar5 != 0x381)))) &&
                     ((uVar5 != 0x399 && ((uVar5 != 0x408 && (uVar5 != 0x409)))))))) &&
                (*(int *)(iVar20 + 4) != 0x2c6)))) {
              iVar21 = *(int *)(iVar20 + 0x20);
              iVar6 = *(int *)(iVar21 + 0x10);
              if (iVar6 < 3) {
                uVar25 = *(unsigned *)
                          (*(int *)(*(int *)(*(int *)(*(int *)(iVar20 + 0x28) + 0x18) + 0x33) + 0x20
                                   ) + 0x178);
                PogoDbWriteFlowGraphCond
                          (*(unsigned *)(iVar21 + 8),*(unsigned char *)(iVar21 + 0x14),iVar6,
                           PogoGetBranchStatus((PROBEINFO*)iVar21),uVar25,
                           (*(unsigned short *)(iVar21 + 0x16) >> 0xb) & 1);
              }
              else if (iVar6 == 3) {
LAB_10ca292e:
                PogoDbWriteFlowGraphFallThrough();
              }
              else {
                PogoDbWriteFlowGraphDummy();
              }
            }
            else if ((cVar2 == '\x10') || (uVar5 = *(unsigned *)(iVar20 + 4), uVar5 == 0x2c7)) {
LAB_10ca2a14:
              PogoDbWriteFlowGraphReturn();
            }
            else if (((cVar2 == '\x12') && ((*(int *)(iVar20 + 0x30) == 0 && (uVar5 != 0x2c6)))) &&
                    ((uVar5 < 0x316 ||
                     ((((0x476 < uVar5 || (uVar5 == 0x381)) || (uVar5 == 0x399)) ||
                      ((uVar5 == 0x408 || (uVar5 == 0x409)))))))) {
              PogoDbWriteFlowGraphUncond
                        (*(unsigned *)
                          (*(int *)(*(int *)(*(int *)(iStack_20 + 4) + 0xc) + 0xc) + 0x178));
            }
            else {
              if (uVar5 != 0x2ca) goto LAB_10ca292e;
              if (*(int *)(iVar20 + 0x30) == 0) goto LAB_10ca2a14;
              PogoDbWriteFlowGraphUncond
                        (*(unsigned *)(*(int *)(*(int *)(iVar20 + 0x30) + 0x20) + 0x178));
            }
          }
          else {
            for (puVar15 = PogoValueProbes; puVar15[3] != *(int *)(*(int *)(((int)piStack_3c) + 0x20) + 8);
                puVar15 = (unsigned *)*puVar15) {
            }
            iVar21 = ((int *)puVar15[6])[6];
            if (iVar21 == 0) {
              iVar21 = 0;
            }
            else {
              for (iVar21 = *(int *)(iVar21 + 0x10);
                  (iVar21 != 0 && (*(char *)(iVar21 + 8) != '\x1a'));
                  iVar21 = *(int *)(iVar21 + 0x10)) {
              }
            }
            piVar19 = *(int **)puVar15[6];
            iVar20 = 0;
            piVar14 = piVar19;
            if (piVar19 == (int *)0x0) goto LAB_10ca286c;
            do {
              if (piVar14[6] == 0) {
LAB_10ca27e4:
                iVar20 = iVar20 + 1;
              }
              else {
                iVar6 = *(int *)(piVar14[6] + 0x10);
                cVar2 = *(char *)(iVar6 + 8);
                while (cVar2 != '\x1a') {
                  if ((cVar2 == '\x15') && (*(int *)(iVar6 + 4) == 0x2f1)) {
                    iVar7 = *(int *)(*(int *)(iVar6 + 0x20) + 4);
                    if ((iVar7 == 9) ||
                       ((iVar7 == 5 &&
                        (*(int *)(*(int *)(iVar6 + 0x20) + 8) !=
                         *(int *)(*(int *)(((int)piStack_3c) + 0x20) + 8))))) break;
                  }
                  iVar6 = *(int *)(iVar6 + 0x10);
                  cVar2 = *(char *)(iVar6 + 8);
                }
                if (*(char *)(iVar6 + 8) == '\x1a') {
                  piVar14[6] = iVar6;
                  goto LAB_10ca27e4;
                }
              }
              piVar14 = (int *)*piVar14;
            } while (piVar14 != (int *)0x0);
            if (iVar20 == 0) goto LAB_10ca286c;
            if (iVar21 == 0) {
              uVar25 = 0xffffffff;
            }
            else {
              uVar25 = *(unsigned *)(*(int *)(iVar21 + 0x20) + 0x178);
            }
            PogoDbWriteFlowGraphSwitch
                      (*(unsigned *)(*(int *)(((int)piStack_3c) + 0x20) + 8),
                       (*(unsigned short *)(((int)piStack_3c) + 10) & 0xf000) == 0x1000,uVar25,iVar20,
                       *(unsigned *)(*(int *)(((int)piStack_3c) + 0x20) + 0x24) & 1);
            do {
              iVar21 = piVar19[6];
              if (iVar21 == 0) {
                uVar25 = 0xffffffff;
LAB_10ca285b:
                PogoDbWriteFlowGraphSwitchData(piVar19[2],uVar25);
              }
              else if (*(char *)(iVar21 + 8) == '\x1a') {
                uVar25 = *(unsigned *)(*(int *)(iVar21 + 0x20) + 0x178);
                goto LAB_10ca285b;
              }
              piVar19 = (int *)*piVar19;
            } while (piVar19 != (int *)0x0);
          }
          uVar18 = uVar12;
          if (iStack_20 != 0) {
            piVar19 = *(int **)(piVar13[7] + 0x10);
            piVar14 = (int *)piStack_40[7];
            if (piVar14 != (int *)*piVar19) {
              do {
                if ((char)piVar14[2] == '\x0f') {
                  if ((piVar14[8] == 0) || (*(int *)(piVar14[8] + 4) != 4)) {
                    iVar21 = piVar14[8];
                    uVar25 = 0;
                    if ((iVar21 != 0) && (*(int *)(iVar21 + 8) != 0)) {
                      iVar20 = piVar14[10];
                      if (*(unsigned char *)(iVar20 + 8) == 4) {
                        iVar20 = *(int *)(iVar20 + 0x18);
LAB_10ca2aad:
                        if (iVar20 == 0) goto LAB_10ca2ab1;
                        if (*(char *)(iVar20 + 0x30) == '\x03') goto LAB_10ca2b5c;
                        if ((*(unsigned char *)(iVar21 + 0x49) & 0x10) == 0) {
                          if ((*(unsigned *)(iVar20 + 0x37) & 0x4000) != 0) {
                            if ((*(unsigned char *)(iVar20 + 0xb0) & 0x10) != 0) {
                              iVar20 = *(int *)(iVar20 + 0xac);
                            }
                            if ((*(unsigned *)(iVar20 + 0x37) & 0x1e0) == 0x60) {
                              uVar25 = 0x80000000;
                            }
                          }
                        }
                        else {
                          uVar25 = 0x40000000;
                        }
                        pcVar16 = *(char **)(iVar20 + 4);
                      }
                      else {
                        if ((((1 << (*(unsigned char *)(iVar20 + 8) & 0x1f) & 0x1eU) != 0) &&
                            (iVar20 = **(int **)(*(int *)(iVar20 + 0x18) + 8), iVar20 != 0)) &&
                           ((*(unsigned *)(iVar20 + 0x37) & 0x400) != 0)) goto LAB_10ca2aad;
LAB_10ca2ab1:
                        pcVar16 = "<Indirect Call>";
                      }
                      uVar17 = PogoDbLookupFunctionRef
                                         (pcVar16,*(unsigned char *)(iVar21 + 0x49) >> 2 & 1,uVar25);
                      uVar25 = *(unsigned *)(iVar21 + 0x14);
                      uVar23 = *(unsigned *)(iVar21 + 8);
                      uVar24 = *(unsigned *)(iVar21 + 0x10);
LAB_10ca2b56:
                      PogoDbWriteFlowGraphCall(uVar23,uVar24,uVar17,uVar25);
                    }
                  }
                }
                else if ((char)piVar14[2] == '\x15') {
                  if (piVar14[1] == 0x2f1) {
                    if (*(int *)(piVar14[8] + 4) == 4) {
                      uVar23 = *(unsigned *)(piVar14[8] + 8);
                      uVar25 = 0;
                      uVar17 = 0xffffffff;
                      uVar24 = 0xffffffff;
                      goto LAB_10ca2b56;
                    }
                  }
                  else if (piVar14[8] != 0) {
                    uVar23 = *(unsigned *)(piVar14[8] + 8);
                    uVar25 = 0;
                    uVar17 = 0xffffffff;
                    uVar24 = 0xffffffff;
                    goto LAB_10ca2b56;
                  }
                }
LAB_10ca2b5c:
                piVar14 = (int *)*piVar14;
              } while (piVar14 != (int *)*piVar19);
            }
          }
        }
      }
      else {
        do {
          bVar1 = *(unsigned char *)(piVar14 + 2);
          piVar4 = (int *)*piVar14;
          if (((1 << (bVar1 & 0x1f) & 0x5fffe000U) != 0) &&
             (uVar3 = *(unsigned short *)(piVar14 + 5), uVar3 != 0)) {
            if (uVar3 <= uVar11) {
              uVar11 = uVar3;
            }
            iVar21 = iStack_30;
            if (uVar12 <= uVar3) {
              uVar12 = uVar3;
            }
          }
          if (((*(unsigned char *)((int)piVar14 + 9) & 1) == 0) || ((bVar1 == 0x15 && (piVar14[1] == 0x2f1)))
             ) {
            if ((bVar1 == 0x15) && (piVar14[1] == 0x2f1)) {
              if (*(int *)(piVar14[8] + 4) == 9) {
                cVar2 = *(char *)(piVar14[10] + 8);
                if ((cVar2 != '\a') &&
                   (((cVar2 != '\x01' ||
                     (iVar6 = *(int *)(piVar14[10] + 0x18), *(char *)(iVar6 + 4) != '\r')) ||
                    (*(char *)(*(int *)(iVar6 + 0x28) + 8) != '\a')))) {
                  piStack_3c = piVar14;
                }
              }
              else if (*(int *)(piVar14[8] + 4) == 4) {
                iVar20 = iVar20 + 1;
              }
            }
            else if (bVar1 == 0x17) {
              if (piVar14[1] == 0x2f7) {
                bVar8 = true;
              }
              else if (piVar14[1] == 0x2f9) {
                bVar9 = true;
              }
            }
          }
          else if (piVar14[1] == 0xbb) {
            bVar10 = true;
          }
          else {
            if (!bVar8) {
              iVar21 = iVar21 + 1;
              iStack_30 = iVar21;
            }
            if (bVar9) {
              iStack_24 = iStack_24 + 1;
            }
            iStack_44 = iStack_44 + 1;
            if (bVar1 == 0xf) {
              iVar6 = piVar14[8];
              if (((iVar6 != 0) && (*(int *)(iVar6 + 4) != 4)) &&
                 ((*(int *)(iVar6 + 8) != 0 && ((*(unsigned char *)(iVar6 + 0x49) & 0x40) == 0)))) {
                iVar20 = iVar20 + 1;
              }
            }
            else if ((bVar1 == 0x15) && (piVar14[8] != 0)) {
              iVar20 = iVar20 + 1;
            }
          }
          piVar14 = piVar4;
        } while (piVar4 != (int *)**(int **)(piVar19[7] + 0x10));
        if (!bVar10) {
          iStack_20 = iVar20;
          if (piStack_3c == (int *)0x0) goto LAB_10ca262b;
          goto LAB_10ca26a0;
        }
      }
      piStack_40 = piVar13;
    } while (piVar13 != *(int **)(param_3[2] + 4));
  }
  PogoDbWriteFlowGraphEnd(iStack_14,iStack_18);
  return;
}

// 0x10ca2ba0 
void __fastcall PogoFgPrepFinalFG(FUNC* f)
{
  int iVar1;
  int *piVar2;
  unsigned *puVar3;
  int *piVar4;
  unsigned *puVar5;
  int *piVar6;
  unsigned *puVar7;
  int iVar8;
  bool bVar9;
  unsigned *local_8;
  int local_4;
  int param_3 = (int)f;
  
  local_4 = 1;
  puVar3 = (unsigned *)**(unsigned **)(param_3 + 8);
joined_r0x10ca2bbc:
  do {
    if (puVar3 == (unsigned *)0x0) {
      return;
    }
    bVar9 = FPogoHasSwitch != 0;
    local_8 = (unsigned *)*puVar3;
    puVar3[0x5e] = 0xffffffff;
    if (bVar9) {
      piVar4 = *(int **)puVar3[7];
      if (piVar4 != (int *)puVar3[8]) {
        do {
          if ((((char)piVar4[2] == '\x15') && (piVar4[1] == 0x2f1)) &&
             (*(int *)(piVar4[8] + 4) == 5)) {
            iVar8 = piVar4[4];
            if (iVar8 != 0) goto LAB_10ca2c30;
            break;
          }
          piVar4 = (int *)*piVar4;
        } while (piVar4 != (int *)puVar3[8]);
      }
    }
LAB_10ca2d5a:
    iVar8 = *(int *)(puVar3[8] + 0x10);
    if (((*(int *)(iVar8 + 4) != 0x2ca) || (*(int *)(iVar8 + 0x30) != 0)) ||
       (*(int *)(*(int *)(iVar8 + 0x10) + 4) == 0x2d2)) {
      for (puVar7 = *(unsigned **)puVar3[7]; puVar7 != (unsigned *)0x0;
          puVar7 = (unsigned *)*puVar7) {
        if (((*(unsigned char *)((int)puVar7 + 9) & 1) != 0) || (*(char *)(puVar7 + 2) == '\x1b')) {
          puVar3[0x5e] = local_4;
          local_4 = local_4 + 1;
          puVar3 = local_8;
          goto joined_r0x10ca2bbc;
        }
        if (*(char *)(puVar7 + 2) == '\x1a') break;
      }
    }
    puVar3[0x5e] = 0xfffffffd;
    puVar3 = local_8;
  } while( true );
LAB_10ca2c30:
  if ((*(unsigned char *)(iVar8 + 9) & 1) == 0) goto code_r0x10ca2c36;
  local_8 = (unsigned *)FgSplitBlock(f,(BLOCK*)puVar3,(TUPLE*)piVar4);
  for (puVar7 = (unsigned *)puVar3[3]; puVar7 != (unsigned *)0x0; puVar7 = (unsigned *)*puVar7
      ) {
    iVar8 = *(int *)(param_3 + 8);
    puVar5 = *(unsigned **)(iVar8 + 0x20);
    iVar1 = puVar7[3];
    if (puVar5 == (unsigned *)0x0) {
      puVar5 = (unsigned *)getmem(*(unsigned *)(iVar8 + 0x10),*(unsigned *)(iVar8 + 0x18));
    }
    else {
      *(unsigned *)(iVar8 + 0x20) = *puVar5;
    }
    *puVar5 = local_8[3];
    puVar5[1] = *(unsigned *)(iVar1 + 8);
    puVar5[2] = local_8;
    puVar5[3] = iVar1;
    local_8[3] = puVar5;
    *(unsigned **)(iVar1 + 8) = puVar5;
    puVar5[4] = 0;
    *(unsigned char *)(puVar5 + 8) = 0;
    puVar5[6] = 0;
    puVar5[7] = 0;
    puVar5[9] = 0xffffffff;
  }
  iVar8 = puVar3[3];
  while (iVar8 != 0) {
    piVar4 = (int *)puVar3[3];
    iVar8 = *(int *)(param_3 + 8);
    iVar1 = *(int *)(piVar4[2] + 0xc);
    piVar6 = (int *)(piVar4[2] + 0xc);
    while ((iVar1 != 0 && (piVar2 = (int *)*piVar6, piVar2 != piVar4))) {
      iVar1 = *piVar2;
      piVar6 = piVar2;
    }
    *piVar6 = *piVar4;
    piVar6 = (int *)(piVar4[3] + 8);
    iVar1 = *piVar6;
    while ((iVar1 != 0 && (piVar2 = (int *)*piVar6, piVar2 != piVar4))) {
      iVar1 = piVar2[1];
      piVar6 = piVar2 + 1;
    }
    *piVar6 = piVar4[1];
    *piVar4 = *(int *)(iVar8 + 0x20);
    *(int **)(iVar8 + 0x20) = piVar4;
    iVar8 = puVar3[3];
  }
  iVar8 = *(int *)(param_3 + 8);
  puVar7 = *(unsigned **)(iVar8 + 0x20);
  if (puVar7 == (unsigned *)0x0) {
    puVar7 = (unsigned *)getmem(*(unsigned *)(iVar8 + 0x10),*(unsigned *)(iVar8 + 0x18));
  }
  else {
    *(unsigned *)(iVar8 + 0x20) = *puVar7;
  }
  *puVar7 = puVar3[3];
  puVar7[1] = local_8[2];
  puVar7[2] = puVar3;
  puVar7[3] = local_8;
  puVar3[3] = puVar7;
  local_8[2] = puVar7;
  puVar7[4] = 0;
  *(unsigned char *)(puVar7 + 8) = 0;
  puVar7[6] = 0;
  puVar7[7] = 0;
  puVar7[9] = 0xffffffff;
  goto LAB_10ca2d5a;
code_r0x10ca2c36:
  if ((*(char *)(iVar8 + 8) == '\x1a') || (iVar8 = *(int *)(iVar8 + 0x10), iVar8 == 0))
  goto LAB_10ca2d5a;
  goto LAB_10ca2c30;
}

// 0x10ca2dd0 
int __fastcall PogoFgCheckZeroTripTestsAndCalls(FUNC* f, int unused)
{
    BLOCK* b;
    TUPLE* br;
    PROBEINFO* p;
    POGOBR* bi;
    POGOBR* zi;
    TUPLE* t;
    int inv;
    __int64 z0, z1, c0, c1;

    for (b = FIRSTBLK(f); b != 0; b = (BLOCK*)b->n.next) {
        br = PREV(b->end);
        if (!(K(br) == TK_BRANCH && IS_CBRANCH(br) && OPC(br) != 0x2c6))
            continue;
        p = (PROBEINFO*)br->u.ins.x20.pogo;
        if (p == 0)
            return 0;
        if (p->ty10 != 0)
            continue;
        PogoCurCallSite = p->cs;
        bi = PogoLookupBranchInfoFromData(p->cs, p->id, p->b14, 0);
        if (bi == 0)
            return 0;
        if (p->b14 == 1) {
            bi->f14 = 1;
            continue;
        }
        zi = PogoLookupZTripBranchInfo(p);
        if (zi == 0) {
            if (bi->f14 == 0)
                continue;
            inv = 0;
        } else {
            if (zi->f14 != 0)
                continue;
            if (!PogoBranchStatusIsLive(PogoGetBranchStatus(p)))
                continue;
            inv = (PogoGetBranchStatus(p) == 1) ^ (zi->f0c == 1);
        }
        // fold the zero-trip arc counts into the branch's arc counts
        if (PogoGetZTripBranchInfoCount(p, 0, &z0)) {
            if (!PogoGetBranchInfoCount(p, inv, &c0))
                return 0;
            PogoSetBranchInfoCount(p, inv, c0 + z0);
        }
        if (PogoGetZTripBranchInfoCount(p, 1, &z1)) {
            if (!PogoGetBranchInfoCount(p, !inv, &c1))
                return 0;
            PogoSetBranchInfoCount(p, !inv, c1 + z1);
        }
        // and the zero-trip call counts of the calls in the block
        for (t = b->first; t != b->end; t = t->u.h.next) {
            PROBEINFO* cp;
            if (K(t) != TK_CALL || (cp = (PROBEINFO*)t->u.ins.x20.pogo) == 0)
                continue;
            PogoCurCallSite = cp->cs;
            AT8(cp, 0x49) = (AT8(cp, 0x49) & ~2) | (((CURCS->ids[cp->id] >> 0x1d) & 1) << 1);
            if ((AT8(cp, 0x49) & 2) != 0
                && (CURCS->ids[cp->id + 2 + AT8(cp, 0x48) * 2] & 0x20000000) != 0) {
                if (!PogoGetZTripCallInfoCount(cp, 0, &z0)) return 0;
                if (!PogoGetCallInfoCount(cp, 0, &c0)) return 0;
                PogoSetCallInfoCount(cp, 0, c0 + z0);
                if (!PogoGetZTripCallInfoCount(cp, 1, &z1)) return 0;
                if (!PogoGetCallInfoCount(cp, 1, &c1)) return 0;
                PogoSetCallInfoCount(cp, 1, c1 + z1);
            }
        }
    }
    return 1;
}

// 0x10ca30b0 
void __fastcall PogoFgRemoveRedundantExceptProbes(FUNC* f)
{
  unsigned *puVar1;
  int *piVar2;
  int *piVar3;
  int bVar4;
  int *piVar5;
  int in_EAX = (int)f;
  
  for (puVar1 = (unsigned *)**(unsigned **)(in_EAX + 8); puVar1 != (unsigned *)0x0;
      puVar1 = (unsigned *)*puVar1) {
    piVar2 = (int *)puVar1[8];
    bVar4 = false;
    piVar3 = *(int **)puVar1[7];
    while (piVar5 = piVar3, piVar5 != piVar2) {
      piVar3 = (int *)*piVar5;
      if ((((char)piVar5[2] == '\x0f') && (piVar5[8] != 0)) &&
         ((*(unsigned char *)(piVar5[8] + 0x49) & 1) != 0)) {
        bVar4 = true;
      }
      if ((((char)piVar5[2] == '\x15') && (piVar5[1] == 0x2f1)) &&
         ((*(int *)(piVar5[8] + 4) == 4 && (bVar4)))) {
        if ((unsigned *)piVar5[4] != (unsigned *)0x0) {
          *(unsigned *)piVar5[4] = piVar3;
        }
        if (*piVar5 != 0) {
          *(int *)(*piVar5 + 0x10) = piVar5[4];
        }
        piVar5[4] = 0;
        *piVar5 = 0;
      }
    }
  }
  return;
}

// 0x10ca3140 
void __fastcall PogoFgInconsistencyAbort(FUNC* f)
{
  int *piVar1;
  int *piVar2;
  int *piVar3;
  const char* lpMultiByteStr;

  if ((WpaBUPass == 0) && (PogoFlag == 2)) {
    PogoExpandValueProbes(f);
  }
  PogoRemoveProbes(f);
  PogoRemoveIllegalTuples(f);
  piVar1 = *(int **)(**(int **)((int)f + 8) + 0x1c);
  do {
    if (piVar1 == (int *)0x0) {
LAB_10ca31a9:
      if (FPogoSeparatedCode != 0) {
        piVar1 = *(int **)((*(int **)((int)f + 8))[1] + 0x20);
        piVar2 = (int *)**(unsigned **)(**(int **)((int)f + 8) + 0x1c);
        while (piVar3 = piVar2, piVar3 != piVar1) {
          piVar2 = (int *)*piVar3;
          if (piVar3[1] == 0x301) {
            *(int **)piVar3[4] = piVar2;
            *(int *)(*piVar3 + 0x10) = piVar3[4];
            TupFree((TUPLE*)piVar3);
          }
        }
      }
      FPogoSeparatedCode = 0;
      if (PogoFlag == 2) {
        lpMultiByteStr = (const char*)und_name_aux((SSR*)f->entry, 0, 1);
        MultiByteToWideChar(0xfde9,0,lpMultiByteStr,-1,Tmp_wbufname,0x1020);
        warning(4, 0x3c2,Tmp_wbufname);
      }
      PogoFlag = 0;
      return;
    }
    if (((char)piVar1[2] == '\x17') && (piVar1[1] == 0x307)) {
      *(int *)piVar1[4] = *piVar1;
      *(int *)(*piVar1 + 0x10) = piVar1[4];
      TupFree((TUPLE*)piVar1);
      goto LAB_10ca31a9;
    }
    piVar1 = (int *)*piVar1;
  } while( true );
}

// 0x10ca3240 
int __fastcall PogoFgAnnotationPropagation(FUNC* f)
{
    int ok, expanded;
    BLOCK* first;
    TUPLE* t;

    FPogoDontAnnotateTuples = 0;
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    PogoFgInitFlowGraph(f, 0);
    expanded = PogoFgExpandFlow(f);
    if (expanded)
        FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    PogoFgPrepForAnnotation(f, 0);
    PogoFgRemoveRedundantExceptProbes(f);
    ok = PogoFgGatherCounts(f);
    PogoFgInitIgnoredArcs(f);
    PogoFgPropagateCounts(f);
    if (ok) {
        PogoAnnotateBranches(f);
        if (PogoFirstAnnotation != 0)
            PogoFgScaleCountsPropagation(f);
        else
            PogoFgScaleCountsProbability(f);
        PogoScaleRegions = 0;
        if (FPogoProbabilitiesValid)
            PogoFgPropagateCounts(f);
    }
    if (FPogoProbabilitiesValid) {
        // drop the probabilities: clear the label tuples' +0x30
        for (t = FIRSTBLK(f)->first; t != 0; t = t->u.h.next)
            if (K(t) == TK_LABEL)
                AT32(t, 0x30) = 0;
        FPogoProbabilitiesValid = 0;
    }
    PogoFgCheckCountsAux(f, PogoFlakyCounts);
    LineOffset = 0;
    if ((((f)->entry->flags & 0x1000) || ((f)->flags & 0x140000)) && (Wvm_flag || FWvmManagedNative))
        FgUnFixScopeGotoFlow(f);
    PogoAnnotateBranches(f);
    expanded = 0;
    if (f->entry->flags & 0x1000)
        expanded = PogoFgRemoveSimulatedSEHFlow(f);
    first = FIRSTBLK(f);
    if (expanded) {
        FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
        if (first->dom != 0) {
            FgFreeDomInfoGraph(f->fg);
            FgFindDominatorsGraph(f->fg);
        }
    }
    if (PogoCountCheckFailed != 0) {
        PogoFgInconsistencyAbort(f);
        return 0;
    }
    PogoFgThresholdComputation(f);
    if (first->count == 0) {
        PogoScenarioDeadFunction = 1;
        return ok;
    }
    ((BLOCK*)first->n.next)->count = first->count;     // the entry block's count goes to its successor
    PogoScenarioDeadFunction = 0;
    return ok;
}

// 0x10ca33f0 
void __fastcall PogoFgGenProbabilities(FUNC* f)
{
  unsigned *puVar1;
  unsigned *puVar2;
  unsigned *puVar3;
  unsigned *puVar4;
  int iVar5;
  unsigned __int64 *puVar6;
  int *piVar7;
  int iVar8;
  int iVar9;
  unsigned uVar10;
  unsigned uVar11;
  int iVar12;
  bool bVar13;
  unsigned __int64 uVar14;
  __int64 lVar15;
  unsigned *local_14;
  unsigned local_c;
  int local_4;
  int param_3 = (int)f;
  
  puVar1 = (unsigned *)**(unsigned **)(param_3 + 8);
  do {
    if (puVar1 == (unsigned *)0x0) {
      FPogoProbabilitiesValid = 1;
      if (PogoCountCheckFailed != 0) {
        PogoFgInconsistencyAbort(f);
      }
      return;
    }
    if ((*(unsigned char *)(puVar1 + 6) & 1) != 0) {
      iVar5 = puVar1[2];
      iVar9 = 0;
      iVar12 = 0;
      iVar8 = 0;
      if (iVar5 != 0) {
        do {
          if (*(int *)(*(int *)(iVar5 + 8) + 0x178) < (int)puVar1[0x5e]) {
            iVar9 = iVar9 + 1;
            iVar8 = iVar5;
          }
          else {
            iVar12 = iVar12 + 1;
          }
          iVar5 = *(int *)(iVar5 + 4);
        } while (iVar5 != 0);
        if ((0 < iVar12) && (iVar9 == 1)) {
          uVar11 = *(unsigned *)(iVar8 + 0x18);
          iVar5 = *(int *)(iVar8 + 0x1c);
          iVar8 = *(int *)puVar1[7];
          if (uVar11 == 0 && iVar5 == 0) {
            uVar14 = 0;
          }
          else {
            iVar9 = puVar1[0x65];
            if ((iVar9 <= iVar5) &&
               ((((iVar9 < iVar5 || ((unsigned)puVar1[100] < uVar11)) && (FPogoHasScaledInlinee == 0))
                && ((PogoUsingSweepData == 0 && (PogoFlakyCounts == 0)))))) {
              PogoCountCheckFailed = 1;
            }
            uVar14 = MUL4(puVar1[100],iVar9,100000000,0);
            uVar14 = DIV3(uVar14,uVar11,iVar5);
          }
          puVar6 = (unsigned __int64 *)getmem(0,8);
          *(unsigned __int64 **)(iVar8 + 0x30) = puVar6;
          *puVar6 = uVar14;
        }
      }
      uVar10 = puVar1[100];
      uVar11 = puVar1[0x65];
      if (uVar10 != 0 || uVar11 != 0) {
        piVar7 = *(int **)puVar1[7];
        local_c = uVar11;
        if (piVar7 != (int *)puVar1[8]) {
          do {
            if (((*(unsigned char *)((int)piVar7 + 9) & 1) != 0) && (iVar5 = piVar7[8], iVar5 != 0)) {
              if (*(int *)(iVar5 + 4) == 0x12) {
                iVar8 = *(int *)(iVar5 + 0x2c);
                uVar11 = *(unsigned *)(iVar5 + 0x28);
                uVar14 = MUL4(uVar11,iVar8,100000000,0);
                uVar14 = DIV3(uVar14,uVar10,local_c);
                bVar13 = uVar10 < uVar11;
                uVar10 = uVar10 - uVar11;
                uVar11 = (local_c - iVar8) - (unsigned)bVar13;
                *(unsigned __int64 *)(iVar5 + 0x30) = uVar14;
                local_c = uVar11;
              }
              else if ((*(int *)(iVar5 + 4) - 0x14U < 2) && ((char)piVar7[2] != '\x14')) {
                piVar7[8] = 0;
              }
              if (uVar10 == 0 && uVar11 == 0) goto LAB_10ca374f;
            }
            piVar7 = (int *)*piVar7;
          } while (piVar7 != (int *)puVar1[8]);
        }
        if (uVar10 != 0 || uVar11 != 0) {
          iVar5 = *(int *)(puVar1[8] + 0x10);
          if ((*(char *)(iVar5 + 8) == '\x12') &&
             (((*(int *)(iVar5 + 0x30) != 0 || (uVar11 = *(unsigned *)(iVar5 + 4), uVar11 == 0x2c6)) ||
              (((0x315 < uVar11 && (((uVar11 < 0x477 && (uVar11 != 0x381)) && (uVar11 != 0x399))))
               && ((uVar11 != 0x408 && (uVar11 != 0x409)))))))) {
            if (*(int *)(iVar5 + 4) != 0x2c6) {
              iVar5 = *(int *)(iVar5 + 0x20);
              uVar11 = *(unsigned *)(iVar5 + 0x20);
              iVar9 = *(unsigned *)(iVar5 + 0x28) + uVar11;
              iVar8 = *(int *)(iVar5 + 0x2c) + *(int *)(iVar5 + 0x24) +
                      (unsigned)CARRY4(*(unsigned *)(iVar5 + 0x28),uVar11);
              if (iVar9 == 0 && iVar8 == 0) {
                *(unsigned *)(iVar5 + 0x30) = 0;
                *(unsigned *)(iVar5 + 0x34) = 0;
              }
              else {
                uVar14 = MUL4(uVar11,*(int *)(iVar5 + 0x24),100000000,0);
                uVar14 = DIV3(uVar14,iVar9,iVar8);
                *(unsigned __int64 *)(iVar5 + 0x30) = uVar14;
              }
            }
          }
          else if (*(int *)(iVar5 + 4) == 0x2c9) {
            iVar8 = *(int *)(iVar5 + 0x20);
            puVar2 = *(unsigned **)(iVar8 + 0x1c);
            uVar11 = 100000000;
            local_4 = 0;
            if (FPogoHasScaledInlinee == 0) {
              if ((*puVar2 != uVar10) || (puVar2[1] != local_c)) {
                PogoCountCheckFailed = 1;
              }
            }
            else {
              uVar10 = *puVar2;
              local_c = puVar2[1];
            }
            local_14 = (unsigned *)0x0;
            if (*(int *)(iVar5 + 0x30) != 0) {
              uVar14 = MUL4(*(unsigned *)(iVar8 + 0x30),*(unsigned *)(iVar8 + 0x34),
                                100000000,0);
              uVar14 = DIV3(uVar14,uVar10,local_c);
              uVar11 = 100000000 - (unsigned)uVar14;
              local_4 = -(unsigned)(100000000 < (unsigned)uVar14) - (int)((unsigned __int64)uVar14 >> 0x20);
              *(unsigned __int64 *)(iVar8 + 0x38) = uVar14;
            }
            for (puVar3 = *(unsigned **)(iVar5 + 0x34); puVar3 != (unsigned *)0x0;
                puVar3 = (unsigned *)*puVar3) {
              puVar4 = (unsigned *)puVar3[7];
              uVar14 = MUL4(*puVar4,puVar4[1],100000000,0);
              lVar15 = DIV3(uVar14,uVar10,local_c);
              *(__int64 *)(puVar4 + 6) = lVar15;
              if (lVar15 != 0) {
                bVar13 = uVar11 < (unsigned)lVar15;
                uVar11 = uVar11 - (unsigned)lVar15;
                local_4 = (local_4 - (int)((unsigned __int64)lVar15 >> 0x20)) - (unsigned)bVar13;
                local_14 = puVar4;
              }
            }
            if (uVar11 != 0 || local_4 != 0) {
              if (local_14 == (unsigned *)0x0) {
                puVar2 = (unsigned *)(iVar8 + 0x38);
                uVar10 = *puVar2;
                *puVar2 = *puVar2 + uVar11;
                *(int *)(iVar8 + 0x3c) =
                     *(int *)(iVar8 + 0x3c) + local_4 + (unsigned)CARRY4(uVar10,uVar11);
              }
              else {
                puVar2 = local_14 + 6;
                uVar10 = *puVar2;
                *puVar2 = *puVar2 + uVar11;
                local_14[7] = local_14[7] + local_4 + (unsigned)CARRY4(uVar10,uVar11);
              }
            }
          }
        }
      }
    }
LAB_10ca374f:
    puVar1 = (unsigned *)*puVar1;
  } while( true );
}
#undef MUL4
#undef DIV3
#define MUL4(al, ah, bl, bh) ((unsigned __int64)((__int64)CONCAT44(ah, al) * (__int64)CONCAT44(bh, bl)))
#define DIV3(n, dl, dh) ((__int64)((__int64)(n) / (__int64)CONCAT44(dh, dl)))

// 0x10ca3790 
__int64 __fastcall PogoFgBackArcCount(ARC* a)
{
  int iVar1;
  unsigned uVar2;
  __int64 lVar3;
  __int64 lVar4;
  int param_1 = (int)a;
  
  iVar1 = *(int *)(*(int *)(*(int *)(param_1 + 8) + 0x20) + 0x10);
  if ((*(char *)(iVar1 + 8) == '\x12') &&
     (((*(int *)(iVar1 + 0x30) != 0 || (uVar2 = *(unsigned *)(iVar1 + 4), uVar2 == 0x2c6)) ||
      (((0x315 < *(unsigned *)(iVar1 + 4) && (((*(unsigned *)(iVar1 + 4) < 0x477 && (uVar2 != 0x381)) && (uVar2 != 0x399)))) &&
       ((uVar2 != 0x408 && (uVar2 != 0x409)))))))) {
    int chain = *(int *)(*(int *)(*(int *)(*(int *)(iVar1 + 0x28) + 0x18) + 0x33) + 0x20);
    int base = *(int *)(iVar1 + 0x20);
    if (chain == *(int *)(param_1 + 0xc)) {
      return *(__int64 *)(base + 0x20);
    }
    return *(__int64 *)(base + 0x28);
  }
  lVar3 = 0;
  for (iVar1 = *(int *)(*(int *)(param_1 + 8) + 8); iVar1 != 0; iVar1 = *(int *)(iVar1 + 4)) {
    if (*(char *)(*(int *)(*(int *)(*(int *)(iVar1 + 8) + 0x20) + 0x10) + 8) == '\x14') {
      lVar4 = *(__int64 *)(iVar1 + 0x18);
      lVar3 = lVar4 + lVar3;
    }
    else {
      lVar4 = PogoFgBackArcCount(iVar1);
      lVar3 = lVar4 + lVar3;
    }
  }
  return lVar3;
}

// 0x10ca4184 the byte table of PogoFgGenCountsRegion's switch on the probe kind
const unsigned char DAT_10ca4184[24] = { 0, 0, 7, 7, 0, 7, 7, 7, 7, 1, 7, 7, 2, 7, 7, 3, 1, 7, 4, 5, 6, 6, 7, 1 };

// 0x10ca3850 
void __fastcall PogoFgGenCountsRegion(BLOCK* first, BLOCK* last, __int64 n)
{
  unsigned *puVar1;
  unsigned uVar2;
  unsigned uVar3;
  unsigned *puVar4;
  __int64 lVar5;
  int *piVar6;
  int *piVar7;
  unsigned *puVar8;
  int iVar9;
  unsigned uVar10;
  int *piVar11;
  int iVar12;
  int iVar13;
  bool bVar14;
  unsigned __int64 uVar15;
  __int64 lVar16;
  __int64 lVar17;
  int *local_38;
  int local_34;
  int local_30;
  int *local_2c;
  unsigned *local_28;
  int *param_3 = (int*)first; int *param_4 = (int*)last; unsigned param_5 = (unsigned)n; int param_6 = (int)(n >> 32);
  
  lVar5 = CONCAT44(param_6,param_5);
  local_38 = param_3;
  if (param_4 == (int *)0x0) {
    local_30 = -1;
    goto LAB_10ca3b00;
  }
  piVar11 = (int *)0x0;
  local_2c = (int *)0x0;
  piVar6 = param_3;
  local_34 = param_3[0x5e];
  if (param_3 != param_4) {
    do {
      for (iVar12 = piVar6[2]; iVar12 != 0; iVar12 = *(int *)(iVar12 + 4)) {
        if (*(char *)(iVar12 + 0x20) == '\0') {
          piVar11 = *(int **)(iVar12 + 8);
          uVar10 = piVar6[0x5e];
          iVar9 = piVar11[0x5e];
          if ((((int)uVar10 <= iVar9) &&
              ((*(unsigned *)(*(int *)piVar11[0x57] + (uVar10 >> 6) * 8) &
               ((unsigned*)BIT_masks)[(uVar10 & 0x3f) * 2]) != 0 ||
               (*(unsigned *)(*(int *)piVar11[0x57] + 4 + (uVar10 >> 6) * 8) &
               ((unsigned*)BIT_masks)[(uVar10 & 0x3f) * 2 + 1]) != 0)) && (local_34 < iVar9)) {
            local_34 = iVar9;
            local_2c = piVar11;
          }
        }
        piVar11 = local_2c;
      }
      piVar6 = (int *)*piVar6;
    } while (piVar6 != param_4);
    if (piVar11 != (int *)0x0) goto LAB_10ca3932;
  }
  local_34 = param_4[0x5e];
  piVar11 = param_4;
LAB_10ca3932:
  local_30 = 0;
  for (; param_3 != piVar11; param_3 = (int *)*param_3) {
    iVar12 = *(int *)(param_3[8] + 0x10);
    if ((*(char *)(iVar12 + 8) == '\x12') &&
       ((((*(int *)(iVar12 + 0x30) != 0 || (uVar10 = *(unsigned *)(iVar12 + 4), uVar10 == 0x2c6)) ||
         ((((0x315 < uVar10 && ((uVar10 < 0x477 && (uVar10 != 0x381)))) && (uVar10 != 0x399)) &&
          ((uVar10 != 0x408 && (uVar10 != 0x409)))))) && (*(int *)(iVar12 + 4) != 0x2c6)))) {
      piVar6 = *(int **)param_3[3];
      piVar7 = (int *)param_3[3];
      if (piVar6[3] != *param_3) {
        piVar7 = piVar6;
      }
      if (local_34 < *(int *)(piVar7[3] + 0x178)) {
        local_30 = local_30 + 1;
      }
    }
  }
  iVar12 = *(int *)(piVar11[8] + 0x10);
  if (((*(char *)(iVar12 + 8) == '\x12') &&
      ((((*(int *)(iVar12 + 0x30) != 0 || (uVar10 = *(unsigned *)(iVar12 + 4), uVar10 == 0x2c6)) ||
        ((0x315 < uVar10 &&
         ((((uVar10 < 0x477 && (uVar10 != 0x381)) && (uVar10 != 0x399)) &&
          ((uVar10 != 0x408 && (uVar10 != 0x409)))))))) && (*(int *)(iVar12 + 4) != 0x2c6)))) &&
     (*(int *)(*(int *)(iVar12 + 0x20) + 0x28) != 0 || *(int *)(*(int *)(iVar12 + 0x20) + 0x2c) != 0
     )) {
    local_30 = local_30 + 1;
  }
  if (local_30 == 0) {
    param_5 = 0;
    param_6 = 0;
  }
  do {
    if (local_38 == (int *)0x0) {
      return;
    }
    iVar12 = local_38[2];
    uVar10 = 0;
    iVar9 = 0;
    lVar5 = 0;
    iVar13 = 0;
    if (iVar12 != 0) {
      do {
        if (*(char *)(iVar12 + 0x20) == '\0') {
          if ((*(unsigned char *)(*(int *)(iVar12 + 8) + 0x18) & 1) != 0) {
            iVar13 = iVar13 + 1;
            uVar15 = PogoFgBackArcCount(iVar12);
            *(unsigned __int64 *)(iVar12 + 0x18) = uVar15;
          }
        }
        else {
          bVar14 = CARRY4(uVar10,*(unsigned *)(iVar12 + 0x18));
          uVar10 = uVar10 + *(unsigned *)(iVar12 + 0x18);
          iVar9 = iVar9 + *(int *)(iVar12 + 0x1c) + (unsigned)bVar14;
        }
        lVar5 = CONCAT44(iVar9,uVar10);
        iVar12 = *(int *)(iVar12 + 4);
      } while (iVar12 != 0);
      if (iVar13 != 0) {
        iVar12 = *(int *)local_38[7];
        puVar1 = *(unsigned **)(iVar12 + 0x30);
        uVar2 = *puVar1;
        uVar3 = puVar1[1];
        if (((int)uVar3 < 1) && (((int)uVar3 < 0 || (uVar2 < 0x5f5e101)))) {
          lVar16 = 0;
        }
        else {
          uVar15 = MUL4(uVar2,uVar3,uVar10,iVar9);
          lVar16 = DIV3(uVar15,10000000,0);
          lVar16 = DIV3(lVar16 + 5,10,0);
          lVar16 = lVar16 - lVar5;
          if (((int)((unsigned __int64)lVar16 >> 0x20) < 1) && (lVar16 < 0)) {
            PogoCountCheckFailed = 1;
          }
        }
        lVar5 = lVar16 + lVar5;
        *(unsigned *)(iVar12 + 0x30) = 0;
      }
    }
LAB_10ca3b00:
    *(__int64 *)(local_38 + 100) = lVar5;
    *(unsigned char *)(local_38 + 0x5f) = 1;
    piVar6 = *(int **)local_38[7];
    if (piVar6 != (int *)local_38[8]) {
      do {
        if ((((*(unsigned char *)((int)piVar6 + 9) & 1) != 0) && (iVar12 = piVar6[8], iVar12 != 0)) &&
           (*(int *)(iVar12 + 4) == 0x12)) {
          uVar15 = MUL3(*(unsigned *)(iVar12 + 0x30),*(unsigned *)(iVar12 + 0x34),lVar5);
          lVar16 = DIV3(uVar15,10000000,0);
          lVar16 = DIV3(lVar16 + 5,10,0);
          lVar5 = lVar5 - lVar16;
          *(__int64 *)(iVar12 + 0x28) = lVar16;
        }
        piVar6 = (int *)*piVar6;
      } while (piVar6 != (int *)local_38[8]);
    }
    iVar12 = *(int *)(local_38[8] + 0x10);
    uVar10 = *(unsigned *)(iVar12 + 4);
    if (uVar10 == 0x2c6) {
      piVar6 = (int *)local_38[3];
      if ((piVar6 == (int *)0x0) || (*piVar6 != 0)) {
        piVar11 = (int *)*piVar6;
        piVar7 = piVar6;
        if (piVar11[3] != *local_38) {
          piVar7 = piVar11;
          piVar11 = piVar6;
        }
        *(__int64 *)(piVar7 + 6) = lVar5;
        *(unsigned char *)(piVar7 + 8) = 1;
        piVar11[6] = 0;
        piVar11[7] = 0;
        *(unsigned char *)(piVar11 + 8) = 1;
      }
      else {
        piVar6[6] = 0;
        piVar6[7] = 0;
        *(unsigned char *)(piVar6 + 8) = 1;
      }
    }
    else if ((*(char *)(iVar12 + 8) == '\x12') &&
            ((*(int *)(iVar12 + 0x30) != 0 ||
             ((((0x315 < uVar10 && (uVar10 < 0x477)) &&
               ((uVar10 != 0x381 && ((uVar10 != 0x399 && (uVar10 != 0x408)))))) && (uVar10 != 0x409)
              ))))) {
      piVar6 = (int *)local_38[3];
      piVar11 = (int *)*piVar6;
      iVar12 = *(int *)(iVar12 + 0x20);
      piVar7 = piVar11;
      if (piVar11[3] != *local_38) {
        piVar7 = piVar6;
        piVar6 = piVar11;
      }
      if (local_34 < *(int *)(piVar6[3] + 0x178)) {
        local_30 = local_30 + -1;
        if (local_30 == 0) {
          piVar6[6] = param_5;
          iVar9 = param_6;
LAB_10ca3cb0:
          *(unsigned char *)(piVar6 + 8) = 1;
          piVar6[7] = iVar9;
        }
      }
      else if ((local_34 < *(int *)(piVar7[3] + 0x178)) &&
              (*(int *)(iVar12 + 0x28) != 0 || *(int *)(iVar12 + 0x2c) != 0)) {
        lVar16 = lVar5 - CONCAT44(param_6,param_5);
        iVar9 = (int)((unsigned __int64)lVar16 >> 0x20);
        piVar6[6] = (int)lVar16;
        local_30 = 0;
        goto LAB_10ca3cb0;
      }
      if ((char)piVar6[8] == '\0') {
        if (*(unsigned *)(iVar12 + 0x28) + *(unsigned *)(iVar12 + 0x20) == 0 &&
            *(int *)(iVar12 + 0x2c) + *(int *)(iVar12 + 0x24) +
            (unsigned)CARRY4(*(unsigned *)(iVar12 + 0x28),*(unsigned *)(iVar12 + 0x20)) == 0) {
          lVar16 = 0;
        }
        else {
          // scale the branch's fall-through count by this block's count: (num * 10 / den) * cnt / 10
          lVar16 = (__int64)((double)*(__int64 *)(iVar12 + 0x20) * 10.0 /
                             (double)(*(__int64 *)(iVar12 + 0x20) + *(__int64 *)(iVar12 + 0x28)) *
                             (double)lVar5 / 10.0);
        }
      }
      else {
        lVar16 = *(__int64 *)(piVar6 + 6);
      }
      *(__int64 *)(piVar6 + 6) = lVar16;
      lVar5 = lVar5 - lVar16;
      *(__int64 *)(iVar12 + 0x20) = lVar16;
      *(__int64 *)(piVar7 + 6) = lVar5;
      *(__int64 *)(iVar12 + 0x28) = lVar5;
      *(unsigned char *)(piVar7 + 8) = 1;
      *(unsigned char *)(piVar6 + 8) = 1;
      if (local_34 < *(int *)(piVar6[3] + 0x178)) {
        bVar14 = param_5 < (unsigned)lVar16;
        param_5 = param_5 - (unsigned)lVar16;
        param_6 = (param_6 - (int)((unsigned __int64)lVar16 >> 0x20)) - (unsigned)bVar14;
      }
      else if (local_34 < *(int *)(piVar7[3] + 0x178)) {
        bVar14 = param_5 < (unsigned)lVar5;
        param_5 = param_5 - (unsigned)lVar5;
        param_6 = (param_6 - (int)((unsigned __int64)lVar5 >> 0x20)) - (unsigned)bVar14;
      }
    }
    else if (*(char *)(iVar12 + 8) == '\x14') {
      iVar9 = *(int *)(iVar12 + 0x20);
      param_3 = (int *)0x0;
      if ((*(int *)(iVar12 + 0x30) != 0) &&
         (*(int *)(iVar9 + 0x38) != 0 || *(int *)(iVar9 + 0x3c) != 0)) {
        param_3 = (int *)0x1;
      }
      for (puVar4 = *(unsigned **)(iVar12 + 0x34); puVar4 != (unsigned *)0x0;
          puVar4 = (unsigned *)*puVar4) {
        if (*(int *)(puVar4[7] + 0x18) != 0 || *(int *)(puVar4[7] + 0x1c) != 0) {
          param_3 = (int *)((int)param_3 + 1);
        }
      }
      lVar16 = lVar5;
      if (*(int *)(iVar12 + 0x30) != 0) {
        for (local_28 = (unsigned *)local_38[3]; local_28 != (unsigned *)0x0;
            local_28 = (unsigned *)*local_28) {
          if (local_28[3] == *(int *)(*(int *)(iVar12 + 0x30) + 0x20)) goto LAB_10ca3de6;
        }
        local_28 = (unsigned *)0x0;
LAB_10ca3de6:
        iVar13 = *(int *)(iVar9 + 0x3c);
        iVar9 = *(int *)(iVar9 + 0x38);
        uVar15 = MUL3(iVar9,iVar13,lVar5);
        lVar16 = DIV3(uVar15,10000000,0);
        lVar17 = DIV3(lVar16 + 5,10,0);
        lVar16 = lVar5 - lVar17;
        if (iVar9 != 0 || iVar13 != 0) {
          param_3 = (int *)((int)param_3 + -1);
        }
        *(__int64 *)(local_28 + 6) = lVar17;
        *(unsigned char *)(local_28 + 8) = 1;
      }
      for (puVar4 = *(unsigned **)(iVar12 + 0x34); puVar4 != (unsigned *)0x0;
          puVar4 = (unsigned *)*puVar4) {
        for (puVar8 = (unsigned *)local_38[3]; puVar8 != (unsigned *)0x0;
            puVar8 = (unsigned *)*puVar8) {
          if (puVar8[3] == *(int *)(puVar4[5] + 0x20)) goto LAB_10ca3e76;
        }
        puVar8 = (unsigned *)0x0;
LAB_10ca3e76:
        for (; (*(char *)(puVar8 + 8) != '\0' || (puVar8[3] != *(int *)(puVar4[5] + 0x20)));
            puVar8 = (unsigned *)*puVar8) {
        }
        iVar12 = *(int *)(puVar4[7] + 0x18);
        iVar9 = *(int *)(puVar4[7] + 0x1c);
        if (iVar12 == 0 && iVar9 == 0) {
          lVar17 = 0;
        }
        else if (param_3 == (int *)0x1) {
          param_3 = (int *)0x0;
          lVar17 = lVar16;
          lVar16 = 0;
        }
        else {
          uVar15 = MUL3(iVar12,iVar9,lVar5);
          lVar17 = DIV3(uVar15,10000000,0);
          lVar17 = DIV3(lVar17 + 5,10,0);
          lVar16 = lVar16 - lVar17;
          param_3 = (int *)((int)param_3 + -1);
        }
        *(__int64 *)(puVar8 + 6) = lVar17;
        *(unsigned char *)(puVar8 + 8) = 1;
      }
    }
    else {
      iVar12 = local_38[3];
      if (iVar12 != 0) {
        *(__int64 *)(iVar12 + 0x18) = lVar5;
        *(unsigned char *)(iVar12 + 0x20) = 1;
      }
    }
    if (local_38 == param_4) {
      return;
    }
    local_38 = (int *)*local_38;
  } while( true );
}
#undef MUL4
#undef DIV3
#define MUL4(al, ah, bl, bh) ((unsigned __int64)((__int64)CONCAT44(ah, al) * (__int64)CONCAT44(bh, bl)))
#define DIV3(n, dl, dh) ((__int64)((__int64)(n) / (__int64)CONCAT44(dh, dl)))

// 0x10ca3f40 
int __fastcall PogoFgGatherCounts(FUNC* f)
{
  unsigned *puVar1;
  unsigned char uVar2;
  unsigned *puVar3;
  int iVar4;
  unsigned *puVar5;
  unsigned uVar6;
  unsigned *puVar7;
  unsigned uVar8;
  unsigned uVar9;
  unsigned local_8;
  int param_3 = (int)f;
  
  uVar9 = *DAT_10d0ffb4;
  iVar4 = **(int **)(param_3 + 8);
  local_8 = 0;
  PogoCurCallSite = (void*)(&PogoCallSite);
  uVar8 = DAT_10d0ffb4[1];
  if ((uVar9 & DAT_10d0ffb4[1]) == 0xffffffff) {
    uVar9 = 0;
    uVar8 = 0;
  }
  *(unsigned *)(iVar4 + 400) = uVar9;
  *(unsigned *)(iVar4 + 0x194) = uVar8;
  *(unsigned char *)(iVar4 + 0x17c) = 1;
  puVar5 = (unsigned *)**(unsigned **)(param_3 + 8);
joined_r0x10ca3f98:
  if (puVar5 == (unsigned *)0x0) {
    return local_8;
  }
LAB_10ca3fa0:
  puVar7 = *(unsigned **)puVar5[7];
LAB_10ca3fa5:
  if (puVar7 == (unsigned *)puVar5[8]) {
    puVar5 = (unsigned *)*puVar5;
    goto joined_r0x10ca3f98;
  }
  if (((*(unsigned char *)((int)puVar7 + 9) & 1) == 0) ||
     (puVar3 = (unsigned *)puVar7[8], puVar3 == (unsigned *)0x0)) goto switchD_10ca3fd9_caseD_1;
  PogoCurCallSite = (void*)((unsigned char *)*puVar3);
  uVar2 = DAT_10ca4184[puVar3[1]];
                    /* WARNING (jumptable): Sanity check requires truncation of jumptable */
                    /* WARNING: Could not find normalized switch variable to match jumptable */
  switch(uVar2) {
  case 0:
    uVar9 = *(unsigned *)(*(int *)((char*)PogoCurCallSite + 0x1c) + puVar3[2] * 8);
    uVar8 = *(unsigned *)(*(int *)((char*)PogoCurCallSite + 0x1c) + 4 + puVar3[2] * 8);
    if ((uVar9 & uVar8) == 0xffffffff) {
      uVar9 = 0;
      uVar8 = 0;
    }
    goto LAB_10ca4012;
  case 2:
    uVar9 = puVar3[6];
    uVar8 = puVar3[7];
LAB_10ca4012:
    iVar4 = puVar5[0x5e];
    if (*(char *)(puVar5 + 0x5f) == '\0') {
      if (*(int *)((char*)FHasNonReturnCount + iVar4 * 4) == 0) {
        puVar5[100] = uVar9;
        puVar5[0x65] = uVar8;
        *(unsigned char *)(puVar5 + 0x5f) = 1;
        puVar7 = (unsigned *)*puVar7;
        goto LAB_10ca3fa5;
      }
    }
    else if ((*(unsigned char *)(puVar3 + 6) & 2) == 0) {
      if (*(int *)((char*)FHasNonReturnCount + iVar4 * 4) == 0) {
        if ((*(int *)((char*)FHasOutCount + iVar4 * 4) != 0) &&
           ((uVar9 != *(unsigned *)((char*)BlkOutCount + iVar4 * 8) ||
            (uVar8 != *(unsigned *)((char*)BlkOutCount + 4 + iVar4 * 8))))) goto LAB_10ca40d2;
      }
      else {
        puVar1 = (unsigned *)((char*)BlkNonReturnCount + iVar4 * 8);
        uVar6 = puVar5[100] - *puVar1;
        iVar4 = (puVar5[0x65] - *(int *)((char*)BlkNonReturnCount + 4 + iVar4 * 8)) -
                (unsigned)((unsigned)puVar5[100] < *puVar1);
        if (iVar4 <= (int)uVar8) {
          if ((int)uVar8 <= iVar4) goto joined_r0x10ca40a6;
LAB_10ca40d2:
          if (PogoUsingSweepData == 0) {
            puVar7 = (unsigned *)*puVar7;
            PogoCountCheckFailed = 1;
            goto LAB_10ca3fa5;
          }
        }
      }
    }
    else if ((int)puVar5[0x65] <= (int)uVar8) {
      if ((int)uVar8 <= (int)puVar5[0x65]) {
        uVar6 = puVar5[100];
joined_r0x10ca40a6:
        if (uVar9 <= uVar6) break;
      }
      goto LAB_10ca40d2;
    }
    break;
  case 3:
    if (FromInlining == 0) goto code_r0x10ca40f5;
    break;
  case 4:
    PogoFgGatherCallIntrinCounts((BLOCK*)puVar5,(TUPLE*)puVar7,(PROBEINFO*)puVar7[8]);
    puVar7 = (unsigned *)*puVar7;
    goto LAB_10ca3fa5;
  case 5:
    PogoFgGatherBranchCounts((BLOCK*)puVar5,(TUPLE*)puVar7,(PROBEINFO*)puVar7[8]);
    puVar7 = (unsigned *)*puVar7;
    goto LAB_10ca3fa5;
  case 6:
    if ((*(char *)(puVar7 + 2) != '\x14') && (puVar7[1] != 0x10)) break;
    PogoFgGatherSwitchCounts((BLOCK*)puVar5,(TUPLE*)puVar7,(PROBEINFO*)puVar7[8]);
    puVar7 = (unsigned *)*puVar7;
    goto LAB_10ca3fa5;
  default: __assume(0);          // c2's jump table has no bounds check
  }
switchD_10ca3fd9_caseD_1:
  puVar7 = (unsigned *)*puVar7;
  goto LAB_10ca3fa5;
code_r0x10ca40f5:
  puVar5 = (unsigned *)PogoFgGetScaleRegion(param_3,puVar5,puVar7,PogoFirstAnnotation);
  local_8 = 1;
  goto LAB_10ca3fa0;
}

// 0x10ca41a0 
BLOCK* __fastcall PogoFgGetScaleRegion(FUNC* f, BLOCK* b, TUPLE* t, int first)
{
  int iVar1;
  unsigned *puVar2;
  int *piVar3;
  unsigned param_1 = (unsigned)f; unsigned *param_2 = (unsigned*)b; int param_3 = (int)t; int param_4 = first;
  
  iVar1 = param_2[0x5e];
  if (*(int *)((char*)FScaleBlk + 4 + iVar1 * 4) != 0) {
    return (unsigned *)*param_2;
  }
  puVar2 = (unsigned *)getmem(7,0xc);
  *puVar2 = PogoScaleRegions;
  puVar2[1] = *param_2;
  PogoScaleRegions = puVar2;
  *(unsigned *)((char*)FScaleBlk + 4 + iVar1 * 4) = 1;
  GrDeleteEdge(&f->fg->g, (GREDGE*)(param_2[3]));
LAB_10ca4210:
  do {
    param_2 = (unsigned *)*param_2;
    piVar3 = *(int **)param_2[7];
    if (piVar3 != (int *)0x0) {
      while ((*(unsigned char *)((int)piVar3 + 9) & 1) == 0) {
        if (((char)piVar3[2] == '\x1a') || (piVar3 = (int *)*piVar3, piVar3 == (int *)0x0))
        goto LAB_10ca425b;
      }
      if ((((char)piVar3[2] == '\x15') && (piVar3[1] == 0x2f1)) && (*(int *)(piVar3[8] + 4) == 0x10)
         ) {
        if (*(int *)(piVar3[8] + 8) == *(int *)(*(int *)(param_3 + 0x20) + 8)) {
          *(unsigned *)((char*)FScaleBlk + param_2[0x5e] * 4) = 1;
          puVar2[2] = param_2[1];
          GrDeleteEdge(&f->fg->g, (GREDGE*)(param_2[2]));
          if (param_4 == 0) {
            return param_2;
          }
          return (unsigned *)puVar2[1];
        }
        TupRemove((TUPLE*)piVar3);
      }
    }
LAB_10ca425b:
    piVar3 = *(int **)(param_2[8] + 0x10);
    while( true ) {
      if ((((char)piVar3[2] != '\x15') || (piVar3[1] != 0x2f1)) || (*(int *)(piVar3[8] + 4) != 0xf))
      goto LAB_10ca4210;
      if (FPogoProbabilitiesValid != 0) break;
      param_2 = (unsigned *)PogoFgGetScaleRegion(param_1,param_2,piVar3,0);
      piVar3 = *(int **)(param_2[8] + 0x10);
    }
    *(int *)piVar3[4] = *piVar3;
    *(int *)(*piVar3 + 0x10) = piVar3[4];
    TupFree((TUPLE*)piVar3);
  } while( true );
}

// 0x10ca4300 
// arguments: b = block ending in the conditional branch t, p = t's probe record
void __fastcall PogoFgGatherBranchCounts(BLOCK* b, TUPLE* t, PROBEINFO* p)
{
    int num = b->number;
    ARC* a0;                                // the taken arc
    ARC* a1;                                // the fall-through arc
    ARC* tmp;
    int zero0 = 0, zero1 = 0;               // zero the arc when its count is unavailable
    int status;
    __int64 cnt;
    __int64 sum;
    unsigned short fl;

    if (b->n.succs == 0 || b->n.succs->next_succ == 0)
        return;
    a0 = (ARC*)b->n.succs;
    a1 = (ARC*)a0->e.next_succ;
    if (a1->e.dst != b->n.next) {
        tmp = a1; a1 = a0; a0 = tmp;
    }
    fl = p->fl16;
    if (fl & 0x10) {                        // counts already computed into the record
        a1->count = *(__int64*)((char*)p + 0x28);
        a1->count_valid = 1;
        a0->count = *(__int64*)((char*)p + 0x20);
        a0->count_valid = 1;
    } else if (p->ty10 == 5) {
        if (fl & 1) {
            a0->count = 0;
            a0->count_valid = 1;
            p->fl16 &= ~1;
        } else {
            a1->count = 0;
            a1->count_valid = 1;
            p->fl16 &= ~2;
        }
    } else {
        if (fl & 0x80) {
            // scan the predecessors for a back edge into this block's loop (its result is not used)
            for (a1 = (ARC*)b->n.preds; a1 != 0; a1 = (ARC*)a1->e.next_pred) {
                BLOCK* s = (BLOCK*)a1->e.src;
                if (s->number > num && FbvTestBit(num, s->dom) && b->loop == s->loop)
                    break;
            }
        }
        if (p->ty10 > 2) {
            status = 0;
        } else {
            POGOBR* br = PogoLookupBranchInfoFromData(p->cs, p->id, p->b14, p->ty10);
            if (br == 0 || (unsigned)br->f0c > 4) {
                PogoCountCheckFailed = 1;
                return;
            }
            status = br->f0c;
        }
        switch (status) {
        case 0:
            if (PogoBranchInverted(t)) { tmp = a1; a1 = a0; a0 = tmp; }
            break;
        case 1:
            if (!PogoBranchInverted(t)) { tmp = a1; a1 = a0; a0 = tmp; }
            break;
        case 2:
            if (PogoBranchInverted(t)) { tmp = a1; a1 = a0; a0 = tmp; }
            zero1 = 1;
            break;
        case 3:
            if (PogoBranchInverted(t)) { tmp = a1; a1 = a0; a0 = tmp; }
            zero0 = 1;
            break;
        case 4:
            zero0 = zero1 = 1;
            break;
        }
        if (PogoGetBranchInfoCount(p, 0, &cnt)) {
            a0->count = cnt;
            a0->count_valid = 1;
        } else if (zero0) {
            a0->count = 0;
            a0->count_valid = 1;
        }
        if (PogoGetBranchInfoCount(p, 1, &cnt)) {
            a1->count = cnt;
            a1->count_valid = 1;
        } else if (zero1) {
            a1->count = 0;
            a1->count_valid = 1;
        }
    }
    if (!a0->count_valid || !a1->count_valid)
        return;
    sum = a0->count + a1->count;
    if (FHasNonReturnCount[num] != 0)
        sum += ((__int64*)BlkNonReturnCount)[num];
    if (!b->has_count) {
        b->has_count = 1;
        b->count = sum;
        return;
    }
    if (PogoFirstAnnotation == 0 || sum < 0 || (sum >> 32) == 0 && (unsigned)sum == 0) {
        if (PogoNonReturningBlocks == 0) {
            if (sum == b->count)
                return;
            goto mismatch;
        }
    } else {
        PogoNonReturningBlocks = 1;
    }
    if (sum <= b->count)
        return;
mismatch:
    if (PogoUsingSweepData == 0)
        PogoCountCheckFailed = 1;
}

// 0x10ca4620 
void __fastcall PogoFgGatherCallIntrinCounts(BLOCK* b, TUPLE* t, PROBEINFO* p)
{
  unsigned *puVar1;
  int *piVar2;
  unsigned uVar3;
  unsigned char bVar4;
  short sVar5;
  int iVar6;
  int iVar7;
  unsigned uVar8;
  int iVar9;
  int iVar10;
  int bVar11;
  __int64 c0, c1;
  unsigned local_10;
  int local_c;
  unsigned local_8;
  int local_4;
  int param_2 = 0; int param_3 = (int)b; int param_4 = (int)t; int param_5 = (int)p;
  
  iVar9 = FHasOutCount;
  iVar10 = BlkOutCount;
  bVar4 = *(unsigned char *)(param_5 + 0x49);
  iVar6 = *(int *)(param_3 + 0x178);
  if ((bVar4 & 0x20) == 0) {
    if ((((*(char *)(param_4 + 8) != '\x0f') || (*(char *)(*(int *)(param_4 + 0x28) + 8) != '\x04'))
        || (iVar7 = *(int *)(*(int *)(param_4 + 0x28) + 0x18), iVar7 == 0)) ||
       (bVar11 = true, (*(unsigned char *)(iVar7 + 0x20) & 0x80) == 0)) {
      bVar11 = false;
    }
    if ((bVar4 & 1) == 0) {
      if (FPogoDontAnnotateTuples == 0) {
        param_2 = *(int *)((char*)PogoCurCallSite + 0x20);
        *(unsigned char *)(param_5 + 0x49) =
             *(unsigned char *)(param_5 + 0x49) ^
             ((unsigned char)((unsigned)*(unsigned *)(param_2 + *(int *)(param_5 + 8) * 4) >> 0x1d) * '\x02' ^
             *(unsigned char *)(param_5 + 0x49)) & 2;
        if ((*(unsigned char *)(param_5 + 0x49) & 2) == 0) {
          *(unsigned char *)(param_5 + 0x49) = *(unsigned char *)(param_5 + 0x49) | 1;
          return;
        }
      }
      else if ((*(unsigned char *)(param_5 + 0x4a) & 2) != 0) {
        return;
      }
      if (PogoGetCallInfoCount(p, 0, &c0)) {
        local_10 = (unsigned)c0; local_c = (int)(c0 >> 32);
        iVar10 = PogoGetCallInfoCount(p, 1, &c1);
        local_8 = (unsigned)c1; local_4 = (int)(c1 >> 32);
        if (iVar10 == 0) {
          PogoCountCheckFailed = 1;
        }
        if (((local_c <= local_4) && ((local_c < local_4 || (local_10 < local_8)))) &&
           ((*(char *)(param_4 + 8) != '\x13' ||
            (((sVar5 = *(short *)(param_4 + 0x30), sVar5 != 0xdb && (sVar5 != 0x11e)) &&
             (sVar5 != 0x14c)))))) {
          local_10 = local_8;
          local_c = local_4;
        }
        if (*(int *)((char*)FHasOutCount + iVar6 * 4) == 0) {
          *(unsigned *)((char*)FHasOutCount + iVar6 * 4) = 1;
          *(unsigned *)(param_3 + 400) = local_10;
          *(int *)(param_3 + 0x194) = local_c;
          *(unsigned char *)(param_3 + 0x17c) = 1;
        }
        else if ((*(int *)(param_3 + 0x194) <= local_c) &&
                (((*(int *)(param_3 + 0x194) < local_c || (*(unsigned *)(param_3 + 400) < local_10)) &&
                 (PogoUsingSweepData == 0)))) {
          PogoCountCheckFailed = 1;
        }
        iVar10 = BlkOutCount;
        if (bVar11) {
          local_8 = 0;
          local_4 = 0;
        }
        bVar11 = FPogoDontAnnotateTuples == 0;
        *(unsigned *)((char*)BlkOutCount + iVar6 * 8) = local_8;
        *(int *)(iVar10 + 4 + iVar6 * 8) = local_4;
        if (bVar11) {
          *(unsigned char *)(param_5 + 0x49) = *(unsigned char *)(param_5 + 0x49) | 1;
          *(unsigned *)(param_5 + 0x28) = local_10 - local_8;
          *(unsigned *)(param_5 + 0x2c) = (local_c - local_4) - (unsigned)(local_10 < local_8);
        }
      }
    }
    else {
      if ((bVar4 & 2) == 0) {
        return;
      }
      if (bVar11) {
        *(unsigned *)((char*)FHasNonReturnCount + iVar6 * 4) = 0;
        *(unsigned *)(iVar9 + iVar6 * 4) = 1;
        *(unsigned *)(iVar10 + iVar6 * 8) = 0;
        *(unsigned *)(iVar10 + 4 + iVar6 * 8) = 0;
        return;
      }
    }
    iVar10 = BlkNonReturnCount;
    *(unsigned __int64 *)((char*)BlkNonReturnCount + iVar6 * 8) += *(unsigned __int64 *)(param_5 + 0x28);
    *(unsigned *)((char*)FHasNonReturnCount + iVar6 * 4) = 1;
  }
  return;
}

// 0x10ca4830 
void __fastcall PogoFgGatherSwitchCounts(BLOCK* b, TUPLE* t, PROBEINFO* p)
{
  unsigned uVar1;
  int iVar2;
  unsigned *puVar3;
  unsigned uVar4;
  unsigned *puVar5;
  unsigned *puVar6;
  int iVar7;
  int iVar8;
  int *piVar9;
  bool bVar10;
  int unaff_ESI = (int)b; int in_EAX = (int)p; int param_3 = (int)t;
  
  iVar2 = *(int *)(unaff_ESI + 0x178);
  if (*(int *)(param_3 + 4) == 0x10) {
    param_3 = *(int *)(in_EAX + 0x28);
  }
  if (*(int *)(in_EAX + 0x20) == 4) goto LAB_10ca4945;
  if ((*(int *)(param_3 + 0x30) != 0) && (piVar9 = *(int **)(unaff_ESI + 0xc), piVar9 != (int *)0x0)
     ) {
    do {
      if (piVar9[3] == *(int *)(*(int *)(*(int *)(param_3 + 0x30) + 0x10) + 0x20)) {
        if (piVar9 != (int *)0x0) {
          piVar9[6] = *(int *)(in_EAX + 0x30);
          piVar9[7] = *(int *)(in_EAX + 0x34);
          *(unsigned char *)(piVar9 + 8) = 1;
        }
        break;
      }
      piVar9 = (int *)*piVar9;
    } while (piVar9 != (int *)0x0);
  }
  puVar3 = *(unsigned **)(in_EAX + 0x1c);
  if (*(char *)(unaff_ESI + 0x17c) == '\0') {
    *(unsigned *)(unaff_ESI + 400) = *puVar3;
    iVar8 = FHasNonReturnCount;
    *(unsigned *)(unaff_ESI + 0x194) = puVar3[1];
    *(unsigned char *)(unaff_ESI + 0x17c) = 1;
    iVar7 = BlkNonReturnCount;
    if (*(int *)(iVar8 + iVar2 * 4) != 0) {
      *(unsigned __int64 *)(unaff_ESI + 400) += *(unsigned __int64 *)((char*)BlkNonReturnCount + iVar2 * 8);
    }
    goto LAB_10ca4945;
  }
  if (*(int *)((char*)FHasOutCount + iVar2 * 4) == 0) {
    uVar1 = *(unsigned *)(unaff_ESI + 400);
    if (*(int *)((char*)FHasNonReturnCount + iVar2 * 4) == 0) {
      if (uVar1 == *puVar3) {
        bVar10 = *(unsigned *)(unaff_ESI + 0x194) == puVar3[1];
        goto LAB_10ca4939;
      }
    }
    else {
      puVar6 = (unsigned *)((char*)BlkNonReturnCount + iVar2 * 8);
      if (*(unsigned __int64 *)(unaff_ESI + 400) - *(unsigned __int64 *)puVar6
          == *(unsigned __int64 *)puVar3) {
        bVar10 = 1;
LAB_10ca4939:
        if (bVar10) goto LAB_10ca4945;
      }
    }
  }
  else if (*(unsigned *)((char*)BlkOutCount + iVar2 * 8) == *puVar3) {
    bVar10 = *(unsigned *)((char*)BlkOutCount + 4 + iVar2 * 8) == puVar3[1];
    goto LAB_10ca4939;
  }
  PogoCountCheckFailed = 1;
LAB_10ca4945:
  puVar5 = *(unsigned **)(param_3 + 0x34);
  do {
    if (puVar5 == (unsigned *)0x0) {
      for (puVar5 = *(unsigned **)(unaff_ESI + 0xc); puVar5 != (unsigned *)0x0;
          puVar5 = (unsigned *)*puVar5) {
        if (*(char *)(puVar5 + 8) == '\0') {
          puVar5[6] = 0;
          puVar5[7] = 0;
          *(unsigned char *)(puVar5 + 8) = 1;
        }
      }
      return;
    }
    piVar9 = *(int **)(unaff_ESI + 0xc);
    if (piVar9 != (int *)0x0) {
      do {
        if (piVar9[3] == *(int *)(*(int *)(puVar5[5] + 0x10) + 0x20)) goto LAB_10ca496d;
        piVar9 = (int *)*piVar9;
      } while (piVar9 != (int *)0x0);
    }
    piVar9 = (int *)0x0;
LAB_10ca496d:
    if ((char)piVar9[8] == '\0') {
      piVar9[6] = 0;
      piVar9[7] = 0;
      *(unsigned char *)(piVar9 + 8) = 1;
    }
    puVar6 = (unsigned *)puVar5[7];
    *(unsigned __int64 *)((char *)piVar9 + 0x18) += *(unsigned __int64 *)puVar6;
    puVar5 = (unsigned *)*puVar5;
  } while( true );
}

// 0x10ca49c0 
void __fastcall PogoFgInitIgnoredArcs(FUNC* f)
{
  int iVar1;
  unsigned *puVar2;
  int bVar4;
  int *piVar5;
  int *piVar6;
  int bVar7;
  int *in_EAX = (int*)f;

  if ((((in_EAX[0x2b] & 0x140000U) != 0) || ((*(unsigned *)(*in_EAX + 0x20) & 0x1000) != 0)) &&
     (piVar6 = *(int **)in_EAX[2], piVar6 != (int *)0x0)) {
    do {
      iVar1 = piVar6[2];
      bVar7 = iVar1 != 0;
      bVar4 = false;
      for (; iVar1 != 0; iVar1 = *(int *)(iVar1 + 4)) {
        if ((*(unsigned char *)(iVar1 + 0x10) & 0x40) != 0) {
          if (*(char *)(iVar1 + 0x20) == '\0') {
            *(unsigned char *)(iVar1 + 0x20) = 1;
            *(unsigned *)(iVar1 + 0x18) = 0;
            *(unsigned *)(iVar1 + 0x1c) = 0;
          }
          else if ((*(int *)(iVar1 + 0x18) | *(int *)(iVar1 + 0x1c)) != 0) {
            PogoCountCheckFailed = 1;
          }
        }
        else {
          bVar7 = false;
        }
      }
      if (bVar7) {
        if ((*(char *)(*(int *)piVar6[7] + 8) == '\x1b') &&
           ((*(unsigned char *)(*(int *)(*(int *)piVar6[7] + 0x24) + 0x43) & 1) == 0)) {
          bVar4 = true;
        }
        if (*(int *)(piVar6[2] + 4) == 0) {
          piVar5 = (int *)**(int **)(*(int *)(piVar6[2] + 8) + 0x1c);
          if (piVar5 != (int *)0x0) {
            do {
              if (piVar5[1] == 0x2c3) {
                bVar4 = true;
                break;
              }
              if ((char)piVar5[2] == '\x1a')
                break;
              piVar5 = (int *)*piVar5;
            } while (piVar5 != (int *)0x0);
          }
        }
      }
      for (puVar2 = (unsigned *)piVar6[3]; puVar2 != (unsigned *)0x0;
          puVar2 = (unsigned *)*puVar2) {
        if ((*(unsigned char *)(puVar2 + 4) & 0x40) != 0) {
          if (*(char *)(puVar2 + 8) == '\0') {
            *(unsigned char *)(puVar2 + 8) = 1;
            puVar2[6] = 0;
            puVar2[7] = 0;
          }
          else if ((puVar2[6] | puVar2[7]) != 0) {
            PogoCountCheckFailed = 1;
          }
        }
        else {
          bVar7 = false;
        }
      }
      if ((bVar7) || (bVar4)) {
        *(unsigned char *)(piVar6 + 0x5f) = 1;
        piVar6[100] = 0;
        piVar6[0x65] = 0;
      }
      piVar6 = (int *)*piVar6;
    } while (piVar6 != (int *)0x0);
  }
  return;
}

// 0x10ca4ae0 
void __fastcall PogoFgPropagateCounts(FUNC* f)
{
  int iVar1;
  int iVar2;
  int iVar3;
  unsigned *puVar4;
  unsigned uVar5;
  unsigned uVar6;
  unsigned *puVar7;
  int param_3 = (int)f; unsigned param_2 = 0;
  
  for (puVar4 = PogoScaleRegions; puVar4 != (unsigned *)0x0; puVar4 = (unsigned *)*puVar4) {
    if (PogoFirstAnnotation != 0) {
      // c2 pushes exactly 3 stack args here (callee is ret 12).
      PogoFgPropagateCountsRegion((BLOCK*)puVar4[1],(BLOCK*)puVar4[2],1);
    }
    iVar1 = *(int *)(param_3 + 8);
    iVar3 = *(int *)(puVar4[1] + 4);
    puVar7 = *(unsigned **)(iVar1 + 0x20);
    iVar2 = *(int *)puVar4[2];
    if (puVar7 == (unsigned *)0x0) {
      puVar7 = (unsigned *)getmem(*(unsigned *)(iVar1 + 0x10),*(unsigned *)(iVar1 + 0x18));
    }
    else {
      *(unsigned *)(iVar1 + 0x20) = *puVar7;
    }
    *puVar7 = *(unsigned *)(iVar3 + 0xc);
    param_2 = *(unsigned *)(iVar2 + 8);
    puVar7[1] = param_2;
    puVar7[2] = iVar3;
    puVar7[3] = iVar2;
    *(unsigned **)(iVar3 + 0xc) = puVar7;
    *(unsigned **)(iVar2 + 8) = puVar7;
    puVar7[4] = 0;
    *(unsigned char *)(puVar7 + 8) = 0;
    puVar7[6] = 0;
    puVar7[7] = 0;
    puVar7[9] = 0xffffffff;
  }
  uVar5 = (*(unsigned **)(param_3 + 8))[1];
  uVar6 = **(unsigned **)(param_3 + 8);
  PogoFgPropagateCountsRegion((BLOCK*)uVar6,(BLOCK*)uVar5,0);
  return;
}

// 0x10ca4b80 
void __fastcall PogoFgPropagateCountsRegion(BLOCK* first, BLOCK* last, int once)
{
  unsigned *puVar1;
  unsigned *puVar2;
  int iVar3;
  bool bVar4;
  int *piVar5;
  int iVar6;
  int iVar7;
  int *piVar8;
  int *piVar9;
  unsigned uVar10;
  int *piVar11;
  int iVar12;
  unsigned uVar13;
  unsigned uVar14;
  int iVar15;
  bool bVar16;
  bool bVar17;
  int local_30;
  int local_2c;
  unsigned local_20;
  int local_18;
  int *local_14;
  unsigned local_10;
  int local_c;
  unsigned local_8;
  int local_4;
  int *param_3 = (int*)first; int *param_4 = (int*)last; int param_5 = once;
  
  uVar14 = (param_4[0x5e] - param_3[0x5e]) + 2;
  iVar6 = getmem(7,FgBlockCount * 4);
  iVar7 = getmem(7,uVar14 * 4);
  do {
    piVar9 = (int *)*param_4;
    uVar13 = 0;
    local_20 = 0;
    piVar8 = param_3;
    piVar11 = param_3;
    if (param_3 != piVar9) {
      do {
        piVar5 = FScaleBlk;
        piVar8 = param_3;
        if (piVar11[2] == 0) {
          if ((char)piVar11[0x5f] == '\0') {
            if ((piVar11 != param_3) && (piVar8 = piVar5, FScaleBlk[piVar11[0x5e]] == 0)) {
              *(unsigned char *)(piVar11 + 0x5f) = 1;
              piVar11[100] = 0;
              piVar11[0x65] = 0;
            }
            goto LAB_10ca4c38;
          }
LAB_10ca4c41:
          if (*(int *)(iVar6 + piVar11[0x5e] * 4) == 0) {
            *(int **)(iVar7 + uVar13 * 4) = piVar11;
            piVar8 = (int *)((uVar13 + 1) / uVar14);
            uVar13 = (uVar13 + 1) % uVar14;
            *(unsigned *)(iVar6 + piVar11[0x5e] * 4) = 1;
          }
        }
        else {
LAB_10ca4c38:
          if ((char)piVar11[0x5f] != '\0') goto LAB_10ca4c41;
        }
        for (puVar2 = (unsigned *)piVar11[3]; puVar2 != (unsigned *)0x0;
            puVar2 = (unsigned *)*puVar2) {
          if (*(char *)(puVar2 + 8) != '\0') {
            iVar12 = puVar2[3];
            if ((*(char *)(iVar12 + 0x17c) == '\0') &&
               (piVar8 = *(int **)(iVar12 + 0x178), *(int *)(iVar6 + (int)piVar8 * 4) == 0)) {
              *(int *)(iVar7 + uVar13 * 4) = iVar12;
              uVar13 = (uVar13 + 1) % uVar14;
              piVar8 = *(int **)(iVar12 + 0x178);
              *(unsigned *)(iVar6 + (int)piVar8 * 4) = 1;
            }
            if (*(int *)(iVar6 + piVar11[0x5e] * 4) == 0) {
              *(int **)(iVar7 + uVar13 * 4) = piVar11;
              piVar8 = (int *)((uVar13 + 1) / uVar14);
              uVar13 = (uVar13 + 1) % uVar14;
              *(unsigned *)(iVar6 + piVar11[0x5e] * 4) = 1;
            }
          }
        }
        piVar11 = (int *)*piVar11;
      } while (piVar11 != piVar9);
      if (uVar13 != 0) {
        do {
          iVar12 = *(int *)(iVar7 + local_20 * 4);
          local_20 = (local_20 + 1) % uVar14;
          iVar3 = *(int *)(iVar12 + 0x178);
          *(unsigned *)(iVar6 + iVar3 * 4) = 0;
          piVar9 = *(int **)(iVar12 + 0xc);
          bVar4 = false;
          if (piVar9 != (int *)0x0) {
            local_2c = 0;
            local_10 = 0;
            local_c = 0;
            do {
              if ((*(unsigned char *)(piVar9 + 4) & 0x40) == 0) {
                bVar4 = true;
                if ((char)piVar9[8] == '\0') {
                  local_2c = local_2c + 1;
                  local_14 = piVar9;
                }
                else {
                  bVar16 = CARRY4(local_10,piVar9[6]);
                  local_10 = local_10 + piVar9[6];
                  local_c = local_c + piVar9[7] + (unsigned)bVar16;
                }
              }
              piVar9 = (int *)*piVar9;
            } while (piVar9 != (int *)0x0);
          }
          uVar10 = 0;
          iVar15 = *(int *)(iVar12 + 8);
          bVar16 = false;
          if (iVar15 != 0) {
            local_4 = 0;
            local_30 = 0;
            do {
              if ((*(unsigned char *)(iVar15 + 0x10) & 0x40) == 0) {
                bVar16 = true;
                if (*(char *)(iVar15 + 0x20) == '\0') {
                  local_30 = local_30 + 1;
                  local_18 = iVar15;
                }
                else {
                  bVar17 = CARRY4(uVar10,*(unsigned *)(iVar15 + 0x18));
                  uVar10 = uVar10 + *(unsigned *)(iVar15 + 0x18);
                  local_4 = local_4 + *(int *)(iVar15 + 0x1c) + (unsigned)bVar17;
                }
              }
              iVar15 = *(int *)(iVar15 + 4);
              local_8 = uVar10;
            } while (iVar15 != 0);
          }
          piVar8 = (int *)0x0;
          if (*(char *)(iVar12 + 0x17c) == '\0') {
            if ((bVar16) && (local_30 == 0)) {
              *(unsigned *)(iVar12 + 400) = local_8;
              iVar15 = local_4;
LAB_10ca4e29:
              piVar8 = *(int **)(iVar12 + 0x178);
              *(unsigned char *)(iVar12 + 0x17c) = 1;
              *(int *)(iVar12 + 0x194) = iVar15;
              if (*(int *)(iVar6 + (int)piVar8 * 4) == 0) {
                *(int *)(iVar7 + uVar13 * 4) = iVar12;
                uVar13 = (uVar13 + 1) % uVar14;
                piVar8 = *(int **)(iVar12 + 0x178);
                *(unsigned *)(iVar6 + (int)piVar8 * 4) = 1;
              }
            }
            else if ((bVar4) && (local_2c == 0)) {
              if (*(int *)((char*)FHasNonReturnCount + iVar3 * 4) != 0) {
                uVar10 = *(unsigned *)((char*)BlkNonReturnCount + iVar3 * 8);
                bVar17 = CARRY4(local_10,uVar10);
                local_10 = local_10 + uVar10;
                local_c = local_c + *(int *)((char*)BlkNonReturnCount + 4 + iVar3 * 8) + (unsigned)bVar17;
              }
              *(unsigned *)(iVar12 + 400) = local_10;
              iVar15 = local_c;
              goto LAB_10ca4e29;
            }
            if (*(char *)(iVar12 + 0x17c) != '\0') goto LAB_10ca4e6e;
          }
          else {
LAB_10ca4e6e:
            if ((bVar16) && (local_30 == 1)) {
              *(unsigned char *)(local_18 + 0x20) = 1;
              iVar15 = (*(int *)(iVar12 + 0x194) - local_4) -
                       (unsigned)(*(unsigned *)(iVar12 + 400) < local_8);
              *(unsigned *)(local_18 + 0x18) = *(unsigned *)(iVar12 + 400) - local_8;
              *(int *)(local_18 + 0x1c) = iVar15;
              local_30 = 0;
              if ((iVar15 < 1) && (iVar15 < 0)) {
                if (((PogoFlakyCounts == 0) && (FPogoHasScaledInlinee == 0)) &&
                   (FPogoVCallSpeculation == 0)) {
                  PogoCountCheckFailed = 1;
                }
                *(unsigned *)(local_18 + 0x18) = 0;
                *(unsigned *)(local_18 + 0x1c) = 0;
              }
              iVar15 = *(int *)(local_18 + 8);
              piVar8 = *(int **)(iVar15 + 0x178);
              if (*(int *)(iVar6 + (int)piVar8 * 4) == 0) {
                *(int *)(iVar7 + uVar13 * 4) = iVar15;
                uVar13 = (uVar13 + 1) % uVar14;
                piVar8 = *(int **)(iVar15 + 0x178);
                *(unsigned *)(iVar6 + (int)piVar8 * 4) = 1;
              }
            }
            if ((bVar4) && (local_2c == 1)) {
              if (*(int *)((char*)FHasNonReturnCount + iVar3 * 4) == 0) {
                if (*(int *)((char*)FHasOutCount + iVar3 * 4) == 0) {
                  uVar10 = *(unsigned *)(iVar12 + 400);
                  iVar12 = *(int *)(iVar12 + 0x194);
                }
                else {
                  uVar10 = *(unsigned *)((char*)BlkOutCount + iVar3 * 8);
                  iVar12 = *(int *)((char*)BlkOutCount + 4 + iVar3 * 8);
                }
              }
              else {
                puVar1 = (unsigned *)((char*)BlkNonReturnCount + iVar3 * 8);
                uVar10 = *(unsigned *)(iVar12 + 400) - *puVar1;
                iVar12 = (*(int *)(iVar12 + 0x194) - *(int *)((char*)BlkNonReturnCount + 4 + iVar3 * 8)) -
                         (unsigned)(*(unsigned *)(iVar12 + 400) < *puVar1);
              }
              iVar12 = (iVar12 - local_c) - (unsigned)(uVar10 < local_10);
              local_14[6] = uVar10 - local_10;
              piVar8 = (int *)0x0;
              *(unsigned char *)(local_14 + 8) = 1;
              local_14[7] = iVar12;
              local_2c = 0;
              if ((iVar12 < 1) && (iVar12 < 0)) {
                if ((PogoFlakyCounts == 0) &&
                   ((FPogoHasScaledInlinee == 0 && (FPogoVCallSpeculation == 0)))) {
                  PogoCountCheckFailed = 1;
                }
                local_14[6] = 0;
                local_14[7] = 0;
              }
              iVar12 = local_14[3];
              if (*(int *)(iVar6 + *(int *)(iVar12 + 0x178) * 4) == 0) {
                *(int *)(iVar7 + uVar13 * 4) = iVar12;
                piVar8 = (int *)((uVar13 + 1) / uVar14);
                uVar13 = (uVar13 + 1) % uVar14;
                *(unsigned *)(iVar6 + *(int *)(iVar12 + 0x178) * 4) = 1;
              }
            }
          }
        } while (local_20 != uVar13);
      }
    }
    if (param_5 != 0) {
      return;
    }
    iVar12 = PogoFgFixInfiniteLoops((BLOCK*)param_3, (BLOCK*)param_4);
    if (iVar12 == 0) {
      return;
    }
  } while( true );
}

// 0x10ca5020 
int __fastcall PogoFgFixInfiniteLoops(BLOCK* first, BLOCK* last)
{
  unsigned *puVar1;
  int *piVar2;
  unsigned *puVar3;
  unsigned *puVar4;
  unsigned *puVar5;
  int iVar6;
  int iVar7;
  int iVar8;
  unsigned uVar9;
  int iVar10;
  bool bVar11;
  unsigned local_c;
  int *param_1 = (int*)last; unsigned *in_EAX = (unsigned*)first;
  
  puVar1 = (unsigned *)*param_1;
  local_c = 0;
  if (in_EAX == puVar1) {
    return 0;
  }
  do {
    if (*(char *)(in_EAX + 0x5f) == '\0') {
      piVar2 = (int *)in_EAX[3];
      if (((piVar2 == (int *)0x0) || (*piVar2 != 0)) || ((unsigned *)piVar2[3] != in_EAX)) {
        if (FPogoProbabilitiesValid == 0) {
          iVar7 = in_EAX[2];
          iVar10 = 0;
          if (iVar7 != 0) {
            do {
              if ((((int)in_EAX[0x5e] <= *(int *)(*(int *)(iVar7 + 8) + 0x178)) &&
                  (*(char *)(iVar7 + 0x20) == '\0')) &&
                 (iVar10 != 0)) {
                PogoCountCheckFailed = 1;
              }
              iVar10 = iVar7;
              iVar7 = *(int *)(iVar7 + 4);
            } while (iVar7 != 0);
            if (iVar10 != 0) {
              puVar3 = (unsigned *)**(int **)(iVar10 + 8);
              for (puVar5 = in_EAX; puVar5 != puVar3; puVar5 = (unsigned *)*puVar5) {
                if (((WpaBUPass == 0) &&
                    (iVar7 = *(int *)(puVar5[8] + 0x10), *(char *)(iVar7 + 8) == '\x12')) &&
                   ((((*(int *)(iVar7 + 0x30) != 0 || (uVar9 = *(unsigned *)(iVar7 + 4), uVar9 == 0x2c6)
                      ) || (((((0x315 < uVar9 && (uVar9 < 0x477)) && (uVar9 != 0x381)) &&
                             ((uVar9 != 0x399 && (uVar9 != 0x408)))) && (uVar9 != 0x409)))) &&
                    (*(int *)(iVar7 + 4) != 0x2c6)))) {
                  piVar2 = *(int **)(iVar7 + 0x20);
                  iVar7 = piVar2[4];
                  if ((iVar7 != 5) && (iVar7 < 3)) {
                    for (puVar4 = *(unsigned **)
                                   (*(int *)(*piVar2 + 0x18) +
                                   ((unsigned)piVar2[2] % (unsigned)*(unsigned short *)(*piVar2 + 0x34)) * 4);
                        puVar4 != (unsigned *)0x0; puVar4 = (unsigned *)*puVar4) {
                      if ((((unsigned)*(unsigned short *)(puVar4 + 1) == piVar2[2]) &&
                          (*(char *)(puVar4 + 4) == (char)piVar2[5])) && (puVar4[2] == iVar7)) {
                        if ((puVar4 != (unsigned *)0x0) && ((puVar4[3] == 2 || (puVar4[3] == 3))))
                        goto LAB_10ca521c;
                        break;
                      }
                    }
                  }
                  PogoCountCheckFailed = 1;
                }
LAB_10ca521c:
                for (puVar4 = (unsigned *)puVar5[3]; puVar4 != (unsigned *)0x0;
                    puVar4 = (unsigned *)*puVar4) {
                  if (*(char *)(puVar4 + 8) == '\0') {
                    *(unsigned char *)(puVar4 + 8) = 1;
                    puVar4[6] = 0;
                    puVar4[7] = 0;
                    local_c = 1;
                  }
                }
                if (*(char *)(puVar5 + 0x5f) == '\0') {
                  *(unsigned char *)(puVar5 + 0x5f) = 1;
                  puVar5[100] = 0;
                  puVar5[0x65] = 0;
                  local_c = 1;
                }
              }
            }
          }
        }
      }
      else {
        uVar9 = 0;
        iVar10 = 0;
        iVar6 = 0;
        for (iVar7 = in_EAX[2]; iVar7 != 0; iVar7 = *(int *)(iVar7 + 4)) {
          iVar8 = iVar7;
          if (*(char *)(iVar7 + 0x20) != '\0') {
            bVar11 = CARRY4(uVar9,*(unsigned *)(iVar7 + 0x18));
            uVar9 = uVar9 + *(unsigned *)(iVar7 + 0x18);
            iVar10 = iVar10 + *(int *)(iVar7 + 0x1c) + (unsigned)bVar11;
            iVar8 = iVar6;
          }
          iVar6 = iVar8;
        }
        *(unsigned char *)(iVar6 + 0x20) = 1;
        *(unsigned char *)(in_EAX + 0x5f) = 1;
        in_EAX[100] = uVar9;
        in_EAX[0x65] = iVar10;
        *(unsigned *)(iVar6 + 0x18) = 0;
        *(unsigned *)(iVar6 + 0x1c) = 0;
        local_c = 1;
      }
    }
    in_EAX = (unsigned *)*in_EAX;
    if (in_EAX == puVar1) {
      return local_c;
    }
  } while( true );
}

// 0x10ca5290 
void __fastcall PogoFgThresholdComputation(FUNC* f)
{
    struct tagPOGOCOUNTBUCKET* hash[256] = { 0 };
    struct tagPOGOCOUNTBUCKET* v = (struct tagPOGOCOUNTBUCKET*)getmem(7, FgBlockCount * sizeof(struct tagPOGOCOUNTBUCKET));
    struct tagPOGOCOUNTBUCKET* p;
    i64* seg = (i64*)PogoCountSegment;
    i64 step;
    BLOCK* b;
    int n = 0, nseg, i, k, sum;

    // one bucket for each distinct block count, with the number of blocks that have it
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        i64 count = *(i64*)((char*)b + 0x190);
        if (count < 0 && PogoUsingSweepData == 0)
            PogoCountCheckFailed = 1;
        for (p = hash[(unsigned char)count]; p != 0; p = p->next)
            if (p->count == count)
                break;
        if (p == 0) {
            p = &v[n++];
            p->count = count;
            p->next = hash[(unsigned char)count];
            hash[(unsigned char)count] = p;
        }
        p->n++;
    }
    if (n > 1)
        PogoFgQSortBuckets(v, 0, n - 1);
    PogoMaxCount = v[n - 1].count;
    nseg = 7;
    if ((unsigned)FgBlockCount <= 7)
        nseg = FgBlockCount;
    step = PogoMaxCount / nseg;
    // segment i ends at the count that (i + 1) / nseg of the blocks do not exceed
    sum = 0;
    k = 0;
    for (i = 0; i < nseg - 1; i++) {
        int limit = (unsigned)(FgBlockCount * (i + 1)) / (unsigned)nseg - 1;
        while (v[k].n + sum < limit) {
            sum += v[k].n;
            k++;
        }
        seg[i] = v[k].count;
    }
    seg[i] = PogoMaxCount;
    // keep the segments that lie at least one step apart
    k = 0;
    for (i = 0; i < nseg; i++)
        if (seg[k] + step < seg[i])
            seg[++k] = seg[i];
    i = 0;
    while (seg[i++] != PogoMaxCount)
        ;
    PogoNumSegments = i;
}

// 0x10ca54e0 
#define BUCKET_SWAP(a, b) { i64 c_ = (a).count; int n_ = (a).n; (a).count = (b).count; (a).n = (b).n; \
                            (b).count = c_; (b).n = n_; }

void __fastcall PogoFgQSortBuckets(struct tagPOGOCOUNTBUCKET* v, int lo, int hi)
{
    if (lo < hi) {
        int i = lo, j = hi;
        int mid = (lo + hi) / 2;
        i64 pivot;

        BUCKET_SWAP(v[hi], v[mid]);
        pivot = v[hi].count;
        while (i < j) {
            while (v[i].count <= pivot && i < j)
                i++;
            while (v[j].count >= pivot && j > i)
                j--;
            if (i < j)
                BUCKET_SWAP(v[i], v[j]);
        }
        BUCKET_SWAP(v[j], v[hi]);
        PogoFgQSortBuckets(v, lo, i - 1);
        PogoFgQSortBuckets(v, j + 1, hi);
    }
}

// 0x10ca5690 
int __fastcall PogoFgSimulateSEHFlow(FUNC* f)
{
    int changed = 0;
    BLOCK* b;
    TUPLE* t;
    GREDGE* a;
    ITFTRYREC* r;

    FSawOPFINALLYCALL = 0;
    if ((b = (BLOCK*)f->fg->g.first) == 0)
        return changed;
    for (; b; b = (BLOCK*)b->n.next) {
        int allSuccs = 0;
        int allPreds = 0;

        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            u8* pr;

            if ((t->u.h.iflags & 1) == 0)
                continue;
            switch (t->u.h.opcode) {
            case 0x2c2: {                               // a call of a finally block
                TUPLE* p;
                BLOCK* target;

                pr = *(u8**)((char*)t + 0x20);
                PogoCurCallSite = *(void**)pr;
                pr[0x49] ^= ((u8)(((*(unsigned**)((char*)PogoCurCallSite + 0x20))[*(int*)(pr + 8)] >> 29) * 2) ^ pr[0x49]) & 2;
                if ((pr[0x49] & 2) == 0)
                    break;
                FSawOPFINALLYCALL = 1;
                p = TupMakeProbe(1);
                *(int*)(*(char**)((char*)p + 0x20) + 8) = *(int*)(pr + 8) + pr[0x48] * 2;
                p->u.ins.prev = t->u.ins.prev;
                t->u.ins.prev = p;
                p->u.h.next = t;
                p->u.ins.prev->u.h.next = p;
                p = TupMakeProbe(1);
                *(int*)(*(char**)((char*)p + 0x20) + 8) = *(int*)(pr + 8) + pr[0x48] * 2 + 1;
                p->u.h.next = t->u.h.next;
                t->u.h.next = p;
                p->u.ins.prev = t;
                p->u.h.next->u.ins.prev = p;
                b = PogoFgI64SplitBlock(f, b, t);
                pr[0x49] |= 0x20;
                ((ARC*)b->n.preds)->f10 |= 0x40;
                changed = 1;
                target = ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple->u.ins.prev->u.ins.x20.bb;
                for (a = b->n.succs; a; a = a->next_succ)
                    if (a->dst == (GRNODE*)target)
                        break;
                FgChangeSource((ARC*)a, (BLOCK*)b->n.prev, f);
                break;
            }
            case 0xe:
                pr = *(u8**)((char*)t + 0x20);
                if (pr != 0 && (pr[0x49] & 0x40) != 0 && (pr[0x49] & 1) == 0) {
                    b = PogoFgI64SplitBlock(f, b, t);
                    changed = 1;
                }
                break;
            case 0x2c6:
                if (FFgEHFlowIsSpecial == 0 && (a = b->n.succs) != 0 && a->next_succ != 0) {
                    if (a->next_succ->dst != b->n.next)
                        a = a->next_succ;
                    ((ARC*)a)->f10 |= 0x40;
                }
                break;
            case 0x2c3:
            case 0x2d7:
                for (a = b->n.succs; a; a = a->next_succ)
                    ((ARC*)a)->f10 |= 0x40;
                break;
            case 0x2d5:
                allPreds = 1;
                break;
            case 0x2d1: {                               // up to the block that begins with the matching probe
                BLOCK* x = (BLOCK*)b->n.succs->dst;

                while (x) {
                    TUPLE* i = x->first;

                    if (i != 0 && (i = i->u.h.next) != 0)
                        i = i->u.h.next;
                    if (i->u.h.kind == 0x15 && i->u.h.opcode == 0x2f1 && *(int*)(*(char**)((char*)i + 0x20) + 4) == 4)
                        break;
                    x = (BLOCK*)x->n.succs->dst;
                }
                for (a = x->n.preds; a; a = a->next_pred)
                    ((ARC*)a)->f10 |= 0x40;
                allSuccs = 1;
                allPreds = 1;
                break;
            }
            }
        }
        if (allPreds)
            for (a = b->n.preds; a; a = a->next_pred)
                ((ARC*)a)->f10 |= 0x40;
        if (allSuccs)
            for (a = b->n.succs; a; a = a->next_succ)
                ((ARC*)a)->f10 |= 0x40;
    }
    if (FSawOPFINALLYCALL != 0) {
        for (r = Trylist; r; r = *(ITFTRYREC**)r) {
            TUPLE* handler = *(TUPLE**)((char*)r + 0x50);
            TRYNODE* n;

            if (*(int*)((char*)r + 4) != 2 || handler == 0)
                continue;
            for (n = *(TRYNODE**)((char*)r + 0x4c); n; n = n->next) {
                TUPLE* p = n->tuple;

                if (p == 0)
                    continue;
                while (p != 0 && p->u.h.kind != TK_BLOCK)
                    p = p->u.ins.prev;
                FgAddArc(f, p ? p->u.ins.x20.bb : 0,
                         ((SSR_LABEL*)handler->u.instr.src->u.sym.u.ssr)->tuple->u.ins.x20.bb);
            }
        }
    }
    return changed;
}

// 0x10ca5a40 
int __fastcall PogoFgRemoveSimulatedSEHFlow(FUNC* f)
{
  int iVar1;
  unsigned *puVar2;
  unsigned uVar3;
  int iVar4;
  int iVar5;
  int *piVar6;
  unsigned *puVar7;
  unsigned local_4;
  int param_3 = (int)f;
  
  local_4 = 0;
  puVar7 = Trylist;
  if (FSawOPFINALLYCALL != 0) {
    for (; puVar7 != (unsigned *)0x0; puVar7 = (unsigned *)*puVar7) {
      if ((puVar7[1] == 2) && (iVar1 = puVar7[0x14], iVar1 != 0)) {
        for (puVar2 = (unsigned *)puVar7[0x13]; puVar2 != (unsigned *)0x0;
            puVar2 = (unsigned *)*puVar2) {
          iVar4 = puVar2[1];
          if (iVar4 != 0) {
            do {
              if (*(char *)(iVar4 + 8) == '\x1a') {
                iVar5 = *(int *)(iVar4 + 0x20);
                break;
              }
              iVar4 = *(int *)(iVar4 + 0x10);
              iVar5 = 0;
            } while (iVar4 != 0);
            piVar6 = *(int **)(iVar5 + 0xc);
            if (piVar6 != (int *)0x0) {
              do {
                if (piVar6[3] ==
                    *(int *)(*(int *)(*(int *)(*(int *)(*(int *)(iVar1 + 0x28) + 0x18) + 0x33) +
                                     0x10) + 0x20)) goto LAB_10ca5ab4;
                piVar6 = (int *)*piVar6;
              } while (piVar6 != (int *)0x0);
            }
            piVar6 = (int *)0x0;
LAB_10ca5ab4:
            GrDeleteEdge(&f->fg->g, (GREDGE*)(piVar6));
          }
        }
      }
    }
  }
  puVar7 = (unsigned *)**(unsigned **)(param_3 + 8);
  do {
    if (puVar7 == (unsigned *)0x0) {
      return local_4;
    }
    puVar2 = *(unsigned **)puVar7[7];
    if (((((*(unsigned char *)((int)puVar2 + 9) & 1) != 0) && (iVar1 = puVar2[8], iVar1 != 0)) &&
        (puVar7[2] != 0)) && (*(int *)(puVar7[2] + 4) == 0)) {
      if (*(int *)(iVar1 + 4) == 4) {
        if (((puVar2[1] != 0x2d0) && (puVar7[1] != 0)) &&
           ((piVar6 = *(int **)(puVar7[1] + 0xc), piVar6 != (int *)0x0 && (*piVar6 == 0))))
        goto LAB_10ca5b4c;
      }
      else if (((*(int *)(iVar1 + 4) == 0x12) && ((*(unsigned char *)(iVar1 + 0x49) & 2) != 0)) &&
              ((*(unsigned char *)(iVar1 + 0x49) & 0x40) != 0)) {
LAB_10ca5b4c:
        if (puVar2[1] == 0x2c2) {
          uVar3 = *puVar2;
          *(unsigned char *)(iVar1 + 0x49) = *(unsigned char *)(iVar1 + 0x49) & 0xdf;
          TupRemove(uVar3);
          TupRemove(*(unsigned *)(puVar7[7] + 0x10));
        }
        puVar7 = (unsigned *)puVar7[1];
        PogoFgMergeBlockInternal(f, (BLOCK*)puVar7, (BLOCK*)*puVar7, 0);
        local_4 = 1;
      }
    }
    puVar7 = (unsigned *)*puVar7;
  } while( true );
}

// 0x10ca5ba0 
void __fastcall PogoFgInitFlowGraph(FUNC* f, int arg)
{
  unsigned *puVar1;
  unsigned uVar2;
  int *piVar3;
  int iVar4;
  int *piVar5;
  unsigned *puVar6;
  int iVar7;
  int *piVar8;
  int param_3 = (int)f;
  
  puVar1 = (unsigned *)**(unsigned **)(param_3 + 8);
  do {
    if (puVar1 == (unsigned *)0x0) {
      return;
    }
    iVar7 = *(int *)(puVar1[8] + 0x10);
    if ((*(char *)(iVar7 + 8) != '\x14') &&
       ((*(char *)(iVar7 + 8) != '\x12' ||
        (((*(int *)(iVar7 + 0x30) == 0 && (uVar2 = *(unsigned *)(iVar7 + 4), uVar2 != 0x2c6)) &&
         ((uVar2 < 0x316 ||
          ((((0x476 < uVar2 || (uVar2 == 0x381)) || (uVar2 == 0x399)) ||
           ((uVar2 == 0x408 || (uVar2 == 0x409)))))))))))) {
      piVar3 = (int *)puVar1[3];
      while ((piVar8 = piVar3, piVar8 != (int *)0x0 &&
             (piVar3 = (int *)*piVar8, piVar3 != (int *)0x0))) {
        if ((piVar8[2] == piVar3[2]) && (piVar8[3] == piVar3[3])) {
          GrDeleteEdge(&f->fg->g, (GREDGE*)piVar8);
          piVar3 = piVar8;
        }
      }
    }
    if (*(char *)(iVar7 + 8) == '\x0f') {
      iVar7 = *(int *)(iVar7 + 0x28);
      if (*(unsigned char *)(iVar7 + 8) == 4) {
        iVar7 = *(int *)(iVar7 + 0x18);
      }
      else if ((((1 << (*(unsigned char *)(iVar7 + 8) & 0x1f) & 0x1eU) == 0) ||
               (iVar7 = **(int **)(*(int *)(iVar7 + 0x18) + 8), iVar7 == 0)) ||
              ((*(unsigned *)(iVar7 + 0x37) & 0x400) == 0)) goto LAB_10ca5ce8;
      if ((iVar7 != 0) && ((*(unsigned char *)(iVar7 + 0x20) & 0x80) != 0)) {
        piVar3 = (int *)puVar1[3];
        while (piVar3 != (int *)0x0) {
          iVar7 = *(int *)(param_3 + 8);
          iVar4 = *(int *)(piVar3[2] + 0xc);
          piVar8 = (int *)(piVar3[2] + 0xc);
          while ((iVar4 != 0 && (piVar5 = (int *)*piVar8, piVar5 != piVar3))) {
            iVar4 = *piVar5;
            piVar8 = piVar5;
          }
          *piVar8 = *piVar3;
          piVar8 = (int *)(piVar3[3] + 8);
          iVar4 = *piVar8;
          while ((iVar4 != 0 && (piVar5 = (int *)*piVar8, piVar5 != piVar3))) {
            iVar4 = piVar5[1];
            piVar8 = piVar5 + 1;
          }
          *piVar8 = piVar3[1];
          *piVar3 = *(int *)(iVar7 + 0x20);
          *(int **)(iVar7 + 0x20) = piVar3;
          piVar3 = (int *)puVar1[3];
        }
      }
    }
LAB_10ca5ce8:
    for (puVar6 = (unsigned *)puVar1[3]; puVar6 != (unsigned *)0x0;
        puVar6 = (unsigned *)*puVar6) {
      puVar6[4] = 0;
    }
    puVar1 = (unsigned *)*puVar1;
  } while( true );
}

// 0x10ca5d10 
void __fastcall PogoFgPrepForAnnotation(FUNC* f, int arg)
{
  FHasOutCount = getmem(7,FgBlockCount * 4);
  BlkOutCount = getmem(7,FgBlockCount * 8);
  FHasNonReturnCount = getmem(7,FgBlockCount * 4);
  BlkNonReturnCount = getmem(7,FgBlockCount * 8);
  FScaleBlk = getmem(7,FgBlockCount * 4);
  PogoScaleRegions = 0;
  return;

}

// 0x10ca5da0 
int __fastcall PogoFgExpandFlow(FUNC* f)
{
    int changed = 0;

    // c2 tests the entry-block flag first, then Wvm/ManagedNative, then f->flags
    if ((f->entry->flags & 0x1000)
          ? (Wvm_flag != 0 || FWvmManagedNative != 0)
          : ((Wvm_flag != 0 || FWvmManagedNative != 0) && (f->flags & 0x140000)))
        FgFixScopeGotoFlow(f);  // real callee takes f on the stack
    if (f->entry->flags & 0x1000)
        changed = PogoFgSimulateSEHFlow(f);
    if (f->flags & 0x140000)
        PogoFgSimulateEHFlow(f);
    return changed;
}

// 0x10ca5e10 
// scale the counts of the blocks between first and last by (new total / old total); the new total is the entry count
// less what the non-returning blocks carry. Scale factor as the compiler did it in x87: (x * new * 1000 / old + 500) / 1000.
void __fastcall PogoFgScaleRegion(FUNC* f, BLOCK* first, BLOCK* last)
{
    BLOCK* b;
    __int64 newc, oldc;
    GREDGE* e;
    TUPLE* t;

    newc = first->count - PogoNonReturnCount(first->first, first->end);
    b = (BLOCK*)first->n.next;
    oldc = b->count;
#define SC(x) ((__int64)((((double)(__int64)(x) * ((double)newc * 1000.0)) / (double)oldc + 500.0) / 1000.0))
    if (oldc == newc)
        return;
    if (oldc == 0) {
        if (FPogoProbabilitiesValid == 0)
            PogoFgCreateScaledZeroCounts(f, b, (BLOCK*)last->n.prev, newc);
        else
            PogoFgCreateZeroCountProbabilities(f, b, (BLOCK*)last->n.prev, newc);
        return;
    }
    for (; b != last; b = (BLOCK*)b->n.next) {
        int num = b->number;
        __int64* tab;
        b->count = SC(b->count);
        if (FHasNonReturnCount[num] != 0)
            tab = (__int64*)BlkNonReturnCount;
        else if (FHasOutCount[num] != 0)
            tab = (__int64*)BlkOutCount;
        else
            tab = 0;
        if (tab != 0)
            tab[num] = SC(tab[num]);
        for (t = b->first; t != b->end; t = t->u.h.next) {
            PROBEINFO* pi = (PROBEINFO*)t->u.ins.x20.pogo;
            if (K(t) == TK_CALL && pi != 0 && (AT8(pi, 0x49) & 1)) {
                *(__int64*)((char*)pi + 0x28) = SC(*(__int64*)((char*)pi + 0x28));
            } else if (K(t) == TK_INTRINSIC && PogoMdIntrinIsCall(t->u.intrin.intrin)) {
                *(__int64*)((char*)pi + 0x28) = SC(*(__int64*)((char*)pi + 0x28));
            } else if (K(t) == TK_SWITCH) {
                if (AT32(pi, 0x20) != 4) {
                    __int64 total = SC(*(__int64*)((char*)pi + 0x30));
                    TCASE* c;
                    unsigned i;
                    *(__int64*)((char*)pi + 0x30) = total;
                    for (c = (TCASE*)t->u.sw.cases; c != 0; c = (TCASE*)c->h.next) {
                        __int64* cp = (__int64*)c->f1c;
                        *cp = SC(*cp);
                        total += *cp;
                    }
                    **(__int64**)((char*)pi + 0x1c) = total;
                    for (i = 0; i < **(unsigned**)((char*)pi + 0x10); i++) {
                        __int64* tbl = **(__int64***)((char*)pi + 0x18);
                        tbl[i] = SC(tbl[i]);
                    }
                }
            } else if (K(t) == TK_BRANCH && IS_CBRANCH(t) && OPC(t) != 0x2c6) {
                *(__int64*)((char*)pi + 0x20) = SC(*(__int64*)((char*)pi + 0x20));
                *(__int64*)((char*)pi + 0x28) = SC(*(__int64*)((char*)pi + 0x28));
            }
        }
        for (e = b->n.succs; e != 0; e = e->next_succ) {
            ARC* a = (ARC*)e;
            a->count = SC(a->count);
        }
    }
#undef SC
}

// 0x10ca6110 
void __fastcall PogoFgScaleCountsPropagation(FUNC* f)
{
  int iVar1;
  int iVar2;
  int iVar3;
  int *piVar4;
  int iVar5;
  unsigned *puVar6;
  int *piVar7;
  int *piVar8;
  unsigned uVar9;
  int *piVar10;
  int *local_c;
  int param_3 = (int)f;
  
  local_c = (int *)0x0;
  piVar7 = PogoScaleRegions;
  if (PogoScaleRegions != (int *)0x0) {
    do {
      piVar10 = piVar7;
      iVar1 = *(int *)piVar10[2];
      for (piVar7 = *(int **)(*(int *)(piVar10[1] + 4) + 0xc); piVar7 != (int *)0x0;
          piVar7 = (int *)*piVar7) {
        if (piVar7[3] == iVar1) goto LAB_10ca615d;
      }
      piVar7 = (int *)0x0;
LAB_10ca615d:
      iVar2 = *(int *)(param_3 + 8);
      iVar3 = *(int *)(piVar7[2] + 0xc);
      piVar8 = (int *)(piVar7[2] + 0xc);
      while ((iVar3 != 0 && (piVar4 = (int *)*piVar8, piVar4 != piVar7))) {
        iVar3 = *piVar4;
        piVar8 = piVar4;
      }
      *piVar8 = *piVar7;
      piVar8 = (int *)(piVar7[3] + 8);
      iVar3 = *piVar8;
      while ((iVar3 != 0 && (piVar4 = (int *)*piVar8, piVar4 != piVar7))) {
        iVar3 = piVar4[1];
        piVar8 = piVar4 + 1;
      }
      *piVar8 = piVar7[1];
      iVar3 = *(int *)(iVar2 + 0x20);
      *piVar7 = iVar3;
      *(int **)(iVar2 + 0x20) = piVar7;
      PogoFgScaleRegion(f,*(BLOCK**)(piVar10[1] + 4),(BLOCK*)iVar1);
      piVar7 = (int *)*piVar10;
      *piVar10 = (int)local_c;
      local_c = piVar10;
    } while (piVar7 != (int *)0x0);
    do {
      iVar1 = *(int *)(param_3 + 8);
      iVar2 = piVar10[1];
      puVar6 = *(unsigned **)(iVar1 + 0x20);
      iVar3 = *(int *)(iVar2 + 4);
      iVar5 = *(int *)piVar10[2];
      if (puVar6 == (unsigned *)0x0) {
        puVar6 = (unsigned *)getmem(*(unsigned *)(iVar1 + 0x10),*(unsigned *)(iVar1 + 0x18));
      }
      else {
        *(unsigned *)(iVar1 + 0x20) = *puVar6;
      }
      *puVar6 = *(unsigned *)(iVar3 + 0xc);
      uVar9 = *(unsigned *)(iVar2 + 8);
      puVar6[3] = iVar2;
      puVar6[1] = uVar9;
      puVar6[2] = iVar3;
      *(unsigned **)(iVar3 + 0xc) = puVar6;
      *(unsigned **)(iVar2 + 8) = puVar6;
      *(unsigned char *)(puVar6 + 8) = 0;
      puVar6[6] = 0;
      puVar6[7] = 0;
      puVar6[4] = 0;
      puVar6[9] = 0xffffffff;
      puVar6[6] = *(unsigned *)(iVar3 + 400);
      puVar6[7] = *(unsigned *)(iVar3 + 0x194);
      *(unsigned char *)(puVar6 + 8) = 1;
      iVar1 = piVar10[2];
      for (puVar6 = *(unsigned **)(iVar1 + 0xc); puVar6 != (unsigned *)0x0;
          puVar6 = (unsigned *)*puVar6) {
        if ((*(unsigned char *)(puVar6 + 4) & 0x40) == 0) {
          iVar2 = *(int *)(param_3 + 8);
          iVar3 = *(int *)(*(int *)(*(int *)(iVar1 + 0x20) + 0x10) + 0x20);
          puVar6 = *(unsigned **)(iVar2 + 0x20);
          if (puVar6 == (unsigned *)0x0) {
            puVar6 = (unsigned *)
                     getmem(*(unsigned *)(iVar2 + 0x10),*(unsigned *)(iVar2 + 0x18));
          }
          else {
            *(unsigned *)(iVar2 + 0x20) = *puVar6;
          }
          *puVar6 = *(unsigned *)(iVar1 + 0xc);
          puVar6[1] = *(unsigned *)(iVar5 + 8);
          puVar6[2] = iVar1;
          puVar6[3] = iVar5;
          *(unsigned **)(iVar1 + 0xc) = puVar6;
          *(unsigned **)(iVar5 + 8) = puVar6;
          puVar6[6] = 0;
          puVar6[4] = 0;
          *(unsigned char *)(puVar6 + 8) = 0;
          puVar6[7] = 0;
          puVar6[9] = 0xffffffff;
          puVar6[6] = *(unsigned *)(iVar3 + 0x28);
          uVar9 = *(unsigned *)(iVar3 + 0x2c);
          goto LAB_10ca630f;
        }
      }
      iVar2 = *(int *)(param_3 + 8);
      puVar6 = *(unsigned **)(iVar2 + 0x20);
      if (puVar6 == (unsigned *)0x0) {
        puVar6 = (unsigned *)getmem(*(unsigned *)(iVar2 + 0x10),*(unsigned *)(iVar2 + 0x18));
      }
      else {
        *(unsigned *)(iVar2 + 0x20) = *puVar6;
      }
      *puVar6 = *(unsigned *)(iVar1 + 0xc);
      puVar6[1] = *(unsigned *)(iVar5 + 8);
      puVar6[2] = iVar1;
      puVar6[3] = iVar5;
      *(unsigned **)(iVar1 + 0xc) = puVar6;
      *(unsigned **)(iVar5 + 8) = puVar6;
      puVar6[6] = 0;
      puVar6[4] = 0;
      *(unsigned char *)(puVar6 + 8) = 0;
      puVar6[7] = 0;
      puVar6[9] = 0xffffffff;
      puVar6[6] = *(unsigned *)(iVar5 + 400);
      uVar9 = *(unsigned *)(iVar5 + 0x194);
LAB_10ca630f:
      *(unsigned char *)(puVar6 + 8) = 1;
      puVar6[7] = uVar9;
      piVar10 = (int *)*piVar10;
    } while (piVar10 != (int *)0x0);
  }
  PogoFlakyCounts = 1;
  return;
}

// 0x10ca6340 
__declspec(noinline) void __fastcall PogoFgConnectScaleBlock(FUNC*, BLOCK*, BLOCK*);
void __fastcall PogoFgScaleCountsProbability(FUNC* f)
{
  int iVar1;
  int iVar2;
  int *piVar3;
  int *piVar4;
  unsigned *puVar5;
  unsigned *puVar6;
  int *piVar7;
  unsigned *puVar8;
  int param_3 = (int)f;
  
  for (puVar8 = PogoScaleRegions; puVar8 != (unsigned *)0x0; puVar8 = (unsigned *)*puVar8) {
    for (piVar7 = *(int **)(*(int *)(puVar8[1] + 4) + 0xc), iVar1 = *(int *)puVar8[2];
        piVar7 != (int *)0x0; piVar7 = (int *)*piVar7) {
      if (piVar7[3] == iVar1) goto LAB_10ca6375;
    }
    piVar7 = (int *)0x0;
LAB_10ca6375:
    iVar2 = *(int *)(piVar7[2] + 0xc);
    piVar4 = (int *)(piVar7[2] + 0xc);
    iVar1 = *(int *)(param_3 + 8);
    while ((iVar2 != 0 && (piVar3 = (int *)*piVar4, piVar3 != piVar7))) {
      iVar2 = *piVar3;
      piVar4 = piVar3;
    }
    *piVar4 = *piVar7;
    piVar4 = (int *)(piVar7[3] + 8);
    iVar2 = *piVar4;
    while ((iVar2 != 0 && (piVar3 = (int *)*piVar4, piVar3 != piVar7))) {
      iVar2 = piVar3[1];
      piVar4 = piVar3 + 1;
    }
    *piVar4 = piVar7[1];
    *piVar7 = *(int *)(iVar1 + 0x20);
    *(int **)(iVar1 + 0x20) = piVar7;
  }
  puVar8 = (unsigned *)**(unsigned **)(param_3 + 8);
  piVar7 = (int *)0x0;
  do {
    if (puVar8 == (unsigned *)0x0) {
      return;
    }
    if (*(int *)((char*)FScaleBlk + puVar8[0x5e] * 4) != 0) {
      piVar4 = *(int **)(puVar8[7] + 0x10);
      puVar6 = puVar8;
      if (piVar7 != (int *)0x0) {
        if (puVar8[0x5e] == piVar7[0x5e] + 3) {
          PogoFgPropagateCountsRegion((BLOCK*)piVar7,(BLOCK*)puVar8,1);
        }
        else {
          iVar1 = *piVar7;
          if (*(char *)(iVar1 + 0x17c) == '\0') {
            for (puVar5 = (unsigned *)piVar7[3]; puVar5 != (unsigned *)0x0;
                puVar5 = (unsigned *)*puVar5) {
              if (puVar5[3] == iVar1) goto LAB_10ca643d;
            }
            puVar5 = (unsigned *)0x0;
LAB_10ca643d:
            *(unsigned char *)(iVar1 + 0x17c) = 1;
            iVar1 = *piVar7;
            *(unsigned *)(iVar1 + 400) = puVar5[6];
            *(unsigned *)(iVar1 + 0x194) = puVar5[7];
            iVar1 = *(int *)(*piVar7 + 0xc);
            *(unsigned char *)(iVar1 + 0x20) = 1;
            *(unsigned *)(iVar1 + 0x18) = puVar5[6];
            *(unsigned *)(iVar1 + 0x1c) = puVar5[7];
          }
        }
      }
      while (((piVar7 = *(int **)puVar6[7], (char)piVar7[2] != '\x15' || (piVar7[1] != 0x2f1)) ||
             (*(int *)(piVar7[8] + 4) != 0x10))) {
        puVar6 = (unsigned *)*puVar6;
      }
      *(int *)piVar4[4] = *piVar4;
      *(int *)(*piVar4 + 0x10) = piVar4[4];
      TupFree(piVar4);
      *(int *)piVar7[4] = *piVar7;
      *(int *)(*piVar7 + 0x10) = piVar7[4];
      TupFree(piVar7);
      iVar1 = FScaleBlk;
      *(unsigned *)((char*)FScaleBlk + puVar8[0x5e] * 4) = 0;
      *(unsigned *)(iVar1 + puVar6[0x5e] * 4) = 0;
      piVar7 = (int *)puVar6[1];
      puVar8 = (unsigned *)puVar8[1];
      PogoFgConnectScaleBlock(f, (BLOCK*)puVar8, (BLOCK*)*puVar8);
      PogoFgConnectScaleBlock(f, (BLOCK*)piVar7, (BLOCK*)*piVar7);
      PogoFgGenCountsRegion((BLOCK*)*puVar8, (BLOCK*)piVar7, *(__int64*)(puVar8 + 100));
    }
    puVar8 = (unsigned *)*puVar8;
  } while( true );
}

// 0x10ca6540 
BLOCK* __fastcall PogoFgI64SplitBlock(FUNC* f, BLOCK* b, TUPLE* t)
{
    BLOCK* nb = FgSplitBlock(f, b, t);
    GREDGE* e;

    nb->n.succs = b->n.succs;               // the new block takes over the old block's out-edges
    b->n.succs = 0;
    for (e = nb->n.succs; e != 0; e = e->next_succ)
        e->src = &nb->n;
    // FgAddArc(b, nb) inlined in c2; the edge free list is the flow graph's
    {
        char* func = (char*)f->fg;
        void** fl = (void**)(func + 0x20);
        ARC* a;
        if (*fl == 0) {
            a = (ARC*)getmem(*(unsigned*)(func + 0x10), *(unsigned*)(func + 0x18));
        } else {
            a = (ARC*)*fl;
            *fl = *(void**)a;
        }
        a->e.next_succ = b->n.succs;
        a->e.next_pred = nb->n.preds;
        a->e.dst = &nb->n;
        a->e.src = &b->n;
        b->n.succs = &a->e;
        nb->n.preds = &a->e;
        a->f10 = 0;
        a->count_valid = 0;
        a->count = 0;
        a->number = -1;
    }
    return nb;
}

// 0x10ca65c0 
void __fastcall PogoFgMergeBlockInternal(FUNC* f, BLOCK* into, BLOCK* from, int keepEdges)
{
  unsigned *puVar1;
  int *piVar2;
  int param_3 = (int)f; int param_4 = keepEdges; int unaff_EBX = (int)into; int *unaff_EDI = (int*)from;
  
  puVar1 = *(unsigned **)(unaff_EBX + 0xc);
  do {
    if (puVar1 == (unsigned *)0x0) {
LAB_10ca65e5:
      if (param_4 == 0) {
        *(int *)(unaff_EBX + 0xc) = unaff_EDI[3];
      }
      unaff_EDI[3] = 0;
      for (puVar1 = *(unsigned **)(unaff_EBX + 0xc); puVar1 != (unsigned *)0x0;
          puVar1 = (unsigned *)*puVar1) {
        puVar1[2] = unaff_EBX;
      }
      *(int *)(unaff_EBX + 0x20) = unaff_EDI[8];
      piVar2 = (int *)unaff_EDI[7];
      if ((int *)piVar2[4] != (int *)0x0) {
        *(int *)piVar2[4] = *piVar2;
      }
      if (*piVar2 != 0) {
        *(int *)(*piVar2 + 0x10) = piVar2[4];
      }
      piVar2[4] = 0;
      *piVar2 = 0;
      TupFree((TUPLE*)piVar2);
      puVar1 = (unsigned *)unaff_EDI[0x57];
      if (puVar1 != (unsigned *)0x0) {
        *puVar1 = rgbvFreeList[*(char *)(puVar1 + 1)];
        rgbvFreeList[*(char *)(puVar1 + 1)] = puVar1;
      }
      piVar2 = *(int **)(param_3 + 8);
      if ((int *)unaff_EDI[1] == (int *)0x0) {
        *piVar2 = *unaff_EDI;
      }
      else {
        *(int *)unaff_EDI[1] = *unaff_EDI;
      }
      if (*unaff_EDI != 0) {
        *(int *)(*unaff_EDI + 4) = unaff_EDI[1];
        *unaff_EDI = piVar2[7];
        piVar2[7] = (int)unaff_EDI;
        return;
      }
      piVar2[1] = unaff_EDI[1];
      *unaff_EDI = piVar2[7];
      piVar2[7] = (int)unaff_EDI;
      return;
    }
    if ((int *)puVar1[3] == unaff_EDI) {
      if (puVar1 != (unsigned *)0x0) {
        GrDeleteEdge(&f->fg->g, (GREDGE*)puVar1);
      }
      goto LAB_10ca65e5;
    }
    puVar1 = (unsigned *)*puVar1;
  } while( true );
}

// 0x10ca66a0 
void __fastcall PogoFgConnectScaleBlock(FUNC* f, BLOCK* from, BLOCK* to)
{
  int iVar1;
  unsigned *puVar2;
  unsigned uVar3;
  unsigned uVar4;
  int in_EAX = (int)f; int unaff_ESI = (int)from; int unaff_EBX = (int)to;
  
  uVar3 = uVar4 = 0xffffffff;
  if (*(char *)(unaff_ESI + 0x17c) != '\0') {
    uVar4 = *(unsigned *)(unaff_ESI + 400);
    uVar3 = *(unsigned *)(unaff_ESI + 0x194);
  }
  iVar1 = *(int *)(in_EAX + 8);
  puVar2 = *(unsigned **)(iVar1 + 0x20);
  if (puVar2 == (unsigned *)0x0) {
    puVar2 = (unsigned *)getmem(*(unsigned *)(iVar1 + 0x10),*(unsigned *)(iVar1 + 0x18));
  }
  else {
    *(unsigned *)(iVar1 + 0x20) = *puVar2;
  }
  *puVar2 = *(unsigned *)(unaff_ESI + 0xc);
  puVar2[1] = *(unsigned *)(unaff_EBX + 8);
  puVar2[2] = unaff_ESI;
  puVar2[3] = unaff_EBX;
  *(unsigned **)(unaff_ESI + 0xc) = puVar2;
  *(unsigned **)(unaff_EBX + 8) = puVar2;
  puVar2[4] = 0;
  *(unsigned char *)(puVar2 + 8) = 0;
  puVar2[6] = 0;
  puVar2[7] = 0;
  puVar2[9] = 0xffffffff;
  if ((uVar3 & uVar4) != 0xffffffff) {
    *(unsigned char *)(puVar2 + 8) = 1;
    puVar2[6] = uVar4;
    puVar2[7] = uVar3;
  }
  return;
}

// 0x10ca6720 
void __fastcall PogoFgFixRedirectedCompare(TUPLE* br, TUPLE* jmp, int newJump, int toTaken)
{
  unsigned *puVar1;
  char cVar2;
  unsigned *puVar3;
  int iVar4;
  unsigned uVar5;
  bool bVar6;
  int iVar7;
  int iVar8;
  unsigned uVar9;
  int iVar10;
  int iVar11;
  bool bVar12;
  bool bVar13;
  unsigned local_10;
  int local_c;
  int local_4;
  int in_EAX = (int)br; int *param_3 = (int*)jmp; int param_1 = newJump; int param_4 = toTaken;
  
  puVar3 = *(unsigned **)(in_EAX + 0x20);
  cVar2 = (char)param_3[2];
  bVar13 = false;
  if (cVar2 == '\x12') {
    if (param_1 == 0) {
      iVar7 = *(int *)(*(int *)(param_3[10] + 0x18) + 0x33);
    }
    else {
      iVar7 = *param_3;
    }
  }
  else if (cVar2 == '\x14') {
    iVar7 = param_3[0xc];
  }
  else {
    iVar7 = param_3[5];
  }
  iVar7 = *(int *)(iVar7 + 0x20);
  if (cVar2 == '\x12') {
    if (((param_3[0xc] == 0) && (uVar9 = param_3[1], uVar9 != 0x2c6)) &&
       ((uVar9 < 0x316 ||
        ((((0x476 < uVar9 || (uVar9 == 0x381)) || (uVar9 == 0x399)) ||
         ((uVar9 == 0x408 || (uVar9 == 0x409)))))))) {
      if (param_1 == 0) {
        iVar11 = *(int *)(iVar7 + 8);
        bVar12 = false;
        local_10 = 1;
        bVar6 = true;
        if (iVar11 != 0) {
          do {
            iVar10 = *(int *)(*(int *)(*(int *)(iVar11 + 8) + 0x20) + 0x10);
            if (*(char *)(iVar10 + 8) != '\x12') {
LAB_10ca694e:
              local_10 = 0;
              break;
            }
            if ((((*(int *)(iVar10 + 0x30) != 0) || (uVar9 = *(unsigned *)(iVar10 + 4), uVar9 == 0x2c6))
                || ((((0x315 < uVar9 && ((uVar9 < 0x477 && (uVar9 != 0x381)))) && (uVar9 != 0x399))
                    && ((uVar9 != 0x408 && (uVar9 != 0x409)))))) ||
               ((iVar10 = *(int *)(iVar10 + 0x10), *(char *)(iVar10 + 8) == '\x12' &&
                (((*(int *)(iVar10 + 0x30) != 0 || (uVar9 = *(unsigned *)(iVar10 + 4), uVar9 == 0x2c6))
                 || (((0x315 < uVar9 && (((uVar9 < 0x477 && (uVar9 != 0x381)) && (uVar9 != 0x399))))
                     && ((uVar9 != 0x408 && (uVar9 != 0x409)))))))))) {
              if (((*(unsigned char *)(iVar10 + 9) & 8) != 0) ||
                 ((((iVar4 = *(int *)(iVar10 + 0x30), iVar4 != 0 ||
                    (uVar9 = *(unsigned *)(iVar10 + 4), uVar9 == 0x2c6)) ||
                   ((0x315 < uVar9 &&
                    ((((uVar9 < 0x477 && (uVar9 != 0x381)) && (uVar9 != 0x399)) &&
                     ((uVar9 != 0x408 && (uVar9 != 0x409)))))))) &&
                  (iVar8 = PogoGetBranchStatus((PROBEINFO*)*(int *)(iVar10 + 0x20)), iVar8 != 4)))) goto LAB_10ca694e;
              if (((iVar4 == 0) && (uVar9 = *(unsigned *)(iVar10 + 4), uVar9 != 0x2c6)) &&
                 (((uVar9 < 0x316 || (((0x476 < uVar9 || (uVar9 == 0x381)) || (uVar9 == 0x399)))) ||
                  ((uVar9 == 0x408 || (uVar9 == 0x409)))))) {
                bVar12 = true;
              }
              else {
                bVar6 = false;
              }
            }
            iVar11 = *(int *)(iVar11 + 4);
          } while (iVar11 != 0);
          if (((bVar12) && (!bVar6)) && (local_10 != 0)) {
            return;
          }
        }
      }
      uVar9 = 0;
      iVar11 = 0;
      do {
        while( true ) {
          do {
            if (((char)param_3[2] == '\x1a') && (FPogoProbabilitiesValid == 0)) {
              if (!bVar13) {
                uVar5 = *(unsigned *)(param_3[8] + 400);
                local_10 = uVar5 + uVar9;
                local_c = *(int *)(param_3[8] + 0x194) + iVar11 + (unsigned)CARRY4(uVar5,uVar9);
              }
              goto LAB_10ca6a95;
            }
            param_3 = (int *)param_3[4];
          } while (((*(unsigned char *)((int)param_3 + 9) & 1) == 0) || (iVar10 = param_3[8], iVar10 == 0));
          if (*(int *)(iVar10 + 4) == 0x13) break;
          if (*(int *)(iVar10 + 4) == 0x12) {
            bVar12 = uVar9 < *(unsigned *)(iVar10 + 0x28);
            uVar9 = uVar9 - *(unsigned *)(iVar10 + 0x28);
            iVar11 = (iVar11 - *(int *)(iVar10 + 0x2c)) - (unsigned)bVar12;
          }
        }
        local_10 = *(unsigned *)(iVar10 + 0x28) + uVar9;
        local_c = *(int *)(iVar10 + 0x2c) + iVar11 + (unsigned)CARRY4(*(unsigned *)(iVar10 + 0x28),uVar9);
        bVar13 = true;
      } while (FPogoProbabilitiesValid == 0);
      goto LAB_10ca6a95;
    }
    if (((param_3[0xc] != 0) || (uVar9 = param_3[1], uVar9 == 0x2c6)) ||
       (((0x315 < uVar9 && (uVar9 < 0x477)) &&
        ((uVar9 != 0x381 && (((uVar9 != 0x399 && (uVar9 != 0x408)) && (uVar9 != 0x409)))))))) {
      local_10 = *(unsigned *)(param_3[8] + 0x20);
      local_c = *(int *)(param_3[8] + 0x24);
      goto LAB_10ca6a95;
    }
  }
  if (cVar2 == '\x14') {
    local_10 = *(unsigned *)(param_3[8] + 0x30);
    iVar11 = param_3[0xc];
    local_c = *(int *)(param_3[8] + 0x34);
    param_3 = (int *)param_3[0xd];
  }
  else {
    iVar11 = param_3[5];
    local_10 = 0;
    local_c = 0;
  }
  do {
    if (param_3[5] == iVar11) {
      uVar9 = *(unsigned *)param_3[7];
      bVar13 = CARRY4(local_10,uVar9);
      local_10 = local_10 + uVar9;
      local_c = local_c + ((unsigned *)param_3[7])[1] + (unsigned)bVar13;
    }
    param_3 = (int *)*param_3;
  } while (param_3 != (int *)0x0);
  param_3 = (int *)0x0;
LAB_10ca6a95:
  if (local_10 != 0 || local_c != 0) {
    if ((puVar3[4] == 5) ||
       (((int)puVar3[4] < 3 &&
        ((iVar11 = PogoLookupBranchInfoFromData((CALLSITE*)*puVar3, puVar3[2], (unsigned char)puVar3[5], puVar3[4]), iVar11 == 0 ||
         ((*(int *)(iVar11 + 0xc) != 0 && (*(int *)(iVar11 + 0xc) != 1)))))))) {
      if (puVar3[8] == 0 && puVar3[9] == 0) {
        param_4 = 0;
      }
      else {
        param_4 = 1;
      }
    }
    { BLOCK* tb = (BLOCK*)iVar7; TUPLE* ld; GoptFindNextCompareInstr(&tb, &ld, (__int64)CONCAT44(local_c, local_10)); }
    if (param_4 == 0) {
      local_4 = puVar3[0xb];
      uVar9 = puVar3[10];
    }
    else {
      local_4 = puVar3[9];
      uVar9 = puVar3[8];
    }
    if ((local_4 <= local_c) && ((local_4 < local_c || (uVar9 < local_10)))) {
      PogoFgPushCountsUp((TUPLE*)param_3, (__int64)CONCAT44((local_4 - local_c) - (unsigned)(uVar9 < local_10), uVar9 - local_10));
      local_c = local_4;
      local_10 = uVar9;
    }
    if (param_4 == 0) {
      *(__int64 *)(puVar3 + 10) -= CONCAT44(local_c, local_10);
    }
    else {
      *(__int64 *)(puVar3 + 8) -= CONCAT44(local_c, local_10);
    }
    if (((FPogoProbabilitiesValid == 0) && (local_c <= *(int *)(iVar7 + 0x194))) &&
       ((local_c < *(int *)(iVar7 + 0x194) || (local_10 <= *(unsigned *)(iVar7 + 400))))) {
      *(__int64 *)(iVar7 + 400) -= CONCAT44(local_c, local_10);
    }
  }
  return;
}

// 0x10ca6ba0 
void __fastcall PogoFgPushCountsUp(TUPLE* t, __int64 n)
{
  unsigned *puVar1;
  int *piVar2;
  unsigned uVar3;
  char cVar4;
  int iVar5;
  int iVar6;
  int iVar7;
  int param_1 = (int)t; unsigned param_3 = (unsigned)n; int param_4 = (int)(n >> 32);
  
  if (param_1 == 0) {
    return;
  }
  do {
    cVar4 = *(char *)(param_1 + 8);
    if (cVar4 == '\x1a') {
      iVar5 = *(int *)(param_1 + 0x20);
      *(unsigned __int64 *)(iVar5 + 400) += (unsigned __int64)n;
    }
    else {
      if ((cVar4 == '\x12') &&
         ((((*(int *)(param_1 + 0x30) != 0 || (uVar3 = *(unsigned *)(param_1 + 4), uVar3 == 0x2c6)) ||
           (((0x315 < uVar3 && (((uVar3 < 0x477 && (uVar3 != 0x381)) && (uVar3 != 0x399)))) &&
            ((uVar3 != 0x408 && (uVar3 != 0x409)))))) && ((*(unsigned char *)(param_1 + 9) & 8) == 0)))) {
        iVar5 = *(int *)(param_1 + 0x20);
        *(unsigned __int64 *)(iVar5 + 0x28) += (unsigned __int64)n;
        iVar7 = PogoUsingSweepData;
        iVar6 = PogoFlakyCounts;
        if ((iVar6 == 0) && (iVar7 == 0)) {
          if ((*(int *)(iVar5 + 0x2c) < 1) && (*(int *)(iVar5 + 0x2c) < 0)) {
            PogoCountCheckFailed = 1;
          }
        }
        else if ((*(int *)(iVar5 + 0x2c) < 1) && (*(int *)(iVar5 + 0x2c) < 0)) {
          *(unsigned *)(iVar5 + 0x28) = 0;
          *(unsigned *)(iVar5 + 0x2c) = 0;
        }
        *(unsigned __int64 *)(iVar5 + 0x20) -= (unsigned __int64)n;
        if ((iVar6 != 0) || (iVar7 != 0)) {
          if (0 < *(int *)(iVar5 + 0x24)) {
            return;
          }
          if (-1 < *(int *)(iVar5 + 0x24)) {
            return;
          }
          *(unsigned *)(iVar5 + 0x20) = 0;
          *(unsigned *)(iVar5 + 0x24) = 0;
          return;
        }
        if (0 < *(int *)(iVar5 + 0x24)) {
          return;
        }
        if (-1 < *(int *)(iVar5 + 0x24)) {
          return;
        }
        PogoCountCheckFailed = 1;
        return;
      }
      if (cVar4 == '\x1b') {
        return;
      }
      if (((cVar4 == '\x12') && (*(int *)(param_1 + 0x30) == 0)) &&
         (uVar3 = *(unsigned *)(param_1 + 4), uVar3 != 0x2c6)) {
        if (uVar3 <= 0x315) {
          return;
        }
        if (uVar3 >= 0x477) {
          return;
        }
        if (uVar3 == 0x381) {
          return;
        }
        if (uVar3 == 0x399) {
          return;
        }
        if (uVar3 == 0x408) {
          return;
        }
        if (uVar3 == 0x409) {
          return;
        }
      }
    }
    param_1 = *(int *)(param_1 + 0x10);
    if (param_1 == 0) {
      return;
    }
  } while( true );
}

// 0x10ca6d20 
void __fastcall PogoFgFixJccToJcc(TUPLE* a, TUPLE* b, int c)
{
  unsigned *puVar1;
  int iVar2;
  int iVar3;
  unsigned *puVar4;
  int iVar5;
  unsigned uVar6;
  unsigned uVar7;
  int iVar8;
  unsigned *in_EAX = (unsigned*)a; int param_2 = (int)b; int param_3 = c;
  
  iVar2 = in_EAX[8];
  if (param_3 != 0) {
  do {
    in_EAX = (unsigned *)**(int **)(*(int *)(in_EAX[10] + 0x18) + 0x33);
    iVar3 = in_EAX[8];
    iVar5 = *(int *)(iVar3 + 0x24);
    iVar8 = *(int *)(iVar2 + 0x24);
    uVar7 = *(unsigned *)(iVar3 + 0x20);
    uVar6 = *(unsigned *)(iVar2 + 0x20);
    if ((iVar8 < iVar5) || ((iVar8 <= iVar5 && (uVar6 <= uVar7)))) {
LAB_10ca6e03:
      *(unsigned *)(iVar3 + 0x24) = (iVar5 - iVar8) - (unsigned)(uVar7 < uVar6);
      *(unsigned *)(iVar3 + 0x20) = uVar7 - uVar6;
    }
    else {
      puVar4 = in_EAX;
      if (*(int *)(iVar3 + 0x10) == 3) {
        do {
          uVar6 = *(unsigned *)(iVar2 + 0x20);
          puVar1 = (unsigned *)(iVar3 + 0x28);
          uVar7 = *puVar1;
          *puVar1 = *puVar1 - uVar6;
          *(int *)(iVar3 + 0x2c) =
               (*(int *)(iVar3 + 0x2c) - *(int *)(iVar2 + 0x24)) - (unsigned)(uVar7 < uVar6);
          for (puVar4 = (unsigned *)*puVar4;
              (puVar4 != (unsigned *)0x0 && (*(char *)(puVar4 + 2) != '\x12'));
              puVar4 = (unsigned *)*puVar4) {
          }
          if (puVar4 == (unsigned *)0x0) {
            iVar3 = 0;
          }
          else {
            iVar3 = puVar4[8];
          }
        } while (*(int *)(iVar3 + 0x10) == 3);
        iVar5 = *(int *)(iVar3 + 0x24);
        iVar8 = *(int *)(iVar2 + 0x24);
        uVar7 = *(unsigned *)(iVar3 + 0x20);
        uVar6 = *(unsigned *)(iVar2 + 0x20);
        if ((iVar8 <= iVar5) && ((iVar8 < iVar5 || (uVar6 <= uVar7)))) goto LAB_10ca6e03;
      }
      if ((*(int *)(iVar2 + 0x10) == 3) || (*(int *)(iVar2 + 0x10) == 4)) {
        FIntrinsicBranchRedirection = 1;
      }
      *(unsigned *)(iVar2 + 0x28) = *(unsigned *)(iVar3 + 0x28);
      *(unsigned *)(iVar2 + 0x2c) = *(unsigned *)(iVar3 + 0x2c);
      *(unsigned *)(iVar2 + 0x20) = *(unsigned *)(iVar3 + 0x20);
      *(unsigned *)(iVar2 + 0x24) = *(unsigned *)(iVar3 + 0x24);
      *(unsigned *)(iVar3 + 0x20) = 0;
      *(unsigned *)(iVar3 + 0x24) = 0;
    }
    if (*(int *)(*(int *)(in_EAX[10] + 0x18) + 0x33) == param_2) {
      return;
    }
  } while( true );
  }
  iVar5 = *(int *)(param_2 + 0x20);
  if (PogoFlakyCounts != 0) {
    if ((*(int *)(iVar5 + 0x2c) <= *(int *)(iVar2 + 0x24)) &&
       ((*(int *)(iVar5 + 0x2c) < *(int *)(iVar2 + 0x24) ||
        (*(unsigned *)(iVar5 + 0x28) < *(unsigned *)(iVar2 + 0x20))))) {
      *(unsigned *)(iVar5 + 0x28) = 0;
      *(unsigned *)(iVar5 + 0x2c) = 0;
      return;
    }
  }
  uVar6 = *(unsigned *)(iVar2 + 0x20);
  puVar1 = (unsigned *)(iVar5 + 0x28);
  uVar7 = *puVar1;
  *puVar1 = *puVar1 - uVar6;
  *(int *)(iVar5 + 0x2c) =
       (*(int *)(iVar5 + 0x2c) - *(int *)(iVar2 + 0x24)) - (unsigned)(uVar7 < uVar6);
}

// 0x10ca6e60 
void __fastcall PogoFgFixMerge(TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* d, TUPLE* e)
{
  unsigned *puVar1;
  unsigned char bVar2;
  unsigned uVar3;
  unsigned uVar4;
  int iVar5;
  int iVar6;
  bool bVar7;
  int *in_EAX = (int*)a; int *param_1 = (int*)b; int *param_3 = (int*)c; int param_4 = (int)d; int param_5 = (int)e;
  
  bVar2 = *(unsigned char *)((int)in_EAX + 9);
  while ((bVar2 & 1) == 0) {
    in_EAX = (int *)*in_EAX;
    bVar2 = *(unsigned char *)((int)in_EAX + 9);
  }
  do {
    if (in_EAX == param_3) {
      return;
    }
LAB_10ca6e82:
    do {
      param_1 = (int *)*param_1;
      if ((*(unsigned char *)((int)param_1 + 9) & 1) == 0) {
        if (param_1 != (int *)param_4) goto LAB_10ca6e82;
      }
    } while (param_1 == (int *)param_5);
    if (((char)in_EAX[2] == '\x12') &&
       ((in_EAX[0xc] != 0 || (uVar3 = in_EAX[1], uVar3 == 0x2c6)) ||
        (uVar3 > 0x315 && uVar3 < 0x477 && uVar3 != 0x381 && uVar3 != 0x399 &&
         uVar3 != 0x408 && uVar3 != 0x409))) {
      iVar6 = in_EAX[8];
      iVar5 = param_1[8];
      if (iVar6 != 0) {
        *(unsigned __int64 *)(iVar5 + 0x20) += *(unsigned __int64 *)(iVar6 + 0x20);
        *(unsigned __int64 *)(iVar5 + 0x28) += *(unsigned __int64 *)(iVar6 + 0x28);
      }
    }
    else if ((char)in_EAX[2] == '\x0f') {
      iVar6 = in_EAX[8];
      iVar5 = param_1[8];
      if (((iVar6 != 0) && (iVar5 != 0)) &&
         (((*(unsigned char *)(iVar6 + 0x49) & 1) != 0 &&
          ((((*(unsigned char *)(iVar5 + 0x49) & 1) != 0 && ((*(unsigned char *)(iVar6 + 0x49) & 2) != 0)) &&
           ((*(unsigned char *)(iVar5 + 0x49) & 2) != 0)))))) {
        *(unsigned __int64 *)(iVar5 + 0x28) += *(unsigned __int64 *)(iVar6 + 0x28);
      }
    }
    while (in_EAX = (int *)*in_EAX, (*(unsigned char *)((int)in_EAX + 9) & 1) == 0) {
      if (in_EAX == param_3) {
        return;
      }
    }
  } while( true );
}

// 0x10ca6f70 
__int64 __fastcall PogoFgAirlockCount(ARC* a, BLOCK* b)
{
  int *piVar1;
  int iVar2;
  int iVar3;
  unsigned *puVar4;
  unsigned uVar5;
  int iVar6;
  int *piVar7;
  int iVar8;
  unsigned uVar9;
  bool bVar10;
  unsigned *in_EAX = (unsigned*)a; int *param_3 = (int*)b;
  
  for (iVar6 = *(int *)(in_EAX[8] + 0x10); iVar6 != 0; iVar6 = *(int *)(iVar6 + 0x10)) {
    if ((*(unsigned char *)(iVar6 + 9) & 1) != 0) goto LAB_10ca6f9b;
    if (*(char *)(iVar6 + 8) == '\x1a') break;
  }
  iVar6 = 0;
LAB_10ca6f9b:
  if (*(char *)(iVar6 + 8) != '\x12') {
LAB_10ca7079:
    iVar2 = *(int *)(iVar6 + 0x20);
    if (iVar2 != 0) {
      uVar9 = 0;
      iVar8 = 0;
      for (iVar3 = *(int *)(*(int *)(iVar6 + 0x30) + 0x10);
          (iVar3 != 0 && (*(char *)(iVar3 + 8) != '\x1a')); iVar3 = *(int *)(iVar3 + 0x10)) {
      }
      if (param_3[3] == *(int *)(iVar3 + 0x20)) {
        uVar9 = *(unsigned *)(iVar2 + 0x30);
        iVar8 = *(int *)(iVar2 + 0x34);
      }
      for (puVar4 = *(unsigned **)(iVar6 + 0x34); puVar4 != (unsigned *)0x0;
          puVar4 = (unsigned *)*puVar4) {
        for (iVar6 = *(int *)(puVar4[5] + 0x10); (iVar6 != 0 && (*(char *)(iVar6 + 8) != '\x1a'));
            iVar6 = *(int *)(iVar6 + 0x10)) {
        }
        if (param_3[3] == *(int *)(iVar6 + 0x20)) {
          uVar5 = *(unsigned *)puVar4[7];
          bVar10 = CARRY4(uVar9,uVar5);
          uVar9 = uVar9 + uVar5;
          iVar8 = iVar8 + ((unsigned *)puVar4[7])[1] + (unsigned)bVar10;
        }
      }
      return CONCAT44(iVar8,uVar9);
    }
    return *(unsigned __int64 *)(param_3 + 6);
  }
  if (((*(int *)(iVar6 + 0x30) != 0) || (uVar9 = *(unsigned *)(iVar6 + 4), uVar9 == 0x2c6)) ||
     ((0x315 < *(unsigned *)(iVar6 + 4) &&
      ((((*(unsigned *)(iVar6 + 4) < 0x477 && (uVar9 != 0x381)) && (uVar9 != 0x399)) &&
       ((uVar9 != 0x408 && (uVar9 != 0x409)))))))) {
    if (((*(int *)(iVar6 + 0x30) == 0) && (uVar9 = *(unsigned *)(iVar6 + 4), uVar9 != 0x2c6)) &&
       (((*(unsigned *)(iVar6 + 4) <= 0x315 || (0x477 <= *(unsigned *)(iVar6 + 4))) ||
        ((uVar9 == 0x381 || (((uVar9 == 0x399 || (uVar9 == 0x408)) || (uVar9 == 0x409))))))))
    goto LAB_10ca7079;
    if (*(int *)(iVar6 + 4) != 0x2c6) {
      piVar1 = *(int **)in_EAX[3];
      piVar7 = (int *)in_EAX[3];
      if (piVar1[3] != *in_EAX) {
        piVar7 = piVar1;
      }
      if (param_3 != piVar7) {
        return *(unsigned __int64 *)(*(int *)(iVar6 + 0x20) + 0x28);
      }
      return *(unsigned __int64 *)(*(int *)(iVar6 + 0x20) + 0x20);
    }
  }
  return *(unsigned __int64 *)(in_EAX + 100);
}

// 0x10ca7100 
// call: the tail-recursive call; type: probe type for the call count; lab: label tuple whose block holds the loop head
void __fastcall PogoFgHandleTRE(TUPLE* call, int type, TUPLE* lab)
{
    TUPLE* t;
    TUPLE* n;
    unsigned __int64 cnt;
    unsigned __int64 cur;

    if (PogoFlag == 2) {
        PogoCurCallSite = *(void**)ATP(call,0x20);
        PogoGetCallInfoCount((PROBEINFO*)ATP(call,0x20), type, &cnt);
        PogoCurCallSite = (void*)&PogoCallSite;
        cur = *(__int64*)DAT_10d0ffb4;
        if (cur == -1)
            cur = cnt;
        *(__int64*)DAT_10d0ffb4 = cur - cnt;
        PogoInsertCallProbe(call, call, 0);
        for (t = *(TUPLE**)call; K(t) == TK_EHINSTR && OPC(t) == 0x2f1; t = *(TUPLE**)call) {
            PREV(t)->u.h.next = t->u.h.next;        // unlink and free the label
            PREV(t->u.h.next) = PREV(t);
            TupFree(t);
        }
    }
    for (t = (TUPLE*)PREV((TUPLE*)ATP(lab,0x20)); t != 0; t = (TUPLE*)PREV(t))
        if (AT8(t,9) & 1)
            break;
    n = t;
    if (K(n) == TK_BRANCH) {
        if (IS_CBRANCH(n) && OPC(n) == 0x2c6 && !(AT8(n,9) & 8))
            n = TupFindNextInstr(n);
        if (K(n) == TK_BRANCH && IS_CBRANCH(n) && OPC(n) != 0x2c6)
            AT16(ATP(n,0x20), 0x16) |= 0x40;
    }
    ATP(call,0x20) = 0;
}

// 0x10ca7280 
void __fastcall PogoFgSetSegmentLoc(FUNC* f)
{
  char cVar1;
  unsigned *puVar2;
  int uVar3;
  int in_EAX = (int)f;
  
  uVar3 = 1;
  for (puVar2 = *(unsigned **)(**(int **)(in_EAX + 8) + 0x1c); puVar2 != (unsigned *)0x0;
      puVar2 = (unsigned *)*puVar2) {
    cVar1 = *(char *)(puVar2 + 2);
    if ((cVar1 == '\x12') || (cVar1 == '\x1b')) {
      *(unsigned char *)(puVar2 + 7) = uVar3;
    }
    else if ((cVar1 == '\x17') && (puVar2[1] == 0x301)) {
      uVar3 = 0;
    }
  }
  return;
}

// 0x10ca72c0 
__int64 __fastcall PogoFgDynamicInstrCount(FUNC* f)
{
  unsigned *puVar1;
  unsigned *puVar2;
  unsigned uVar4;
  int iVar5;
  unsigned __int64 uVar6;
  int param_1 = (int)f;
  
  uVar6 = 0;
  if ((PogoLogFilename == 0) && ((*(unsigned char *)(Module + 0x44c) & 2) == 0)) {
    return 0;
  }
  puVar1 = (unsigned *)**(unsigned **)(param_1 + 8);
  for (; puVar1 != (unsigned *)0x0; puVar1 = (unsigned *)*puVar1) {
    for (puVar2 = *(unsigned **)puVar1[7]; puVar2 != (unsigned *)puVar1[8]; puVar2 = (unsigned *)*puVar2) {
      if ((((*(unsigned char *)((int)puVar2 + 9) & 1) != 0) && (*(char *)(puVar2 + 2) != '\x15')) &&
         ((*(char *)(puVar2 + 2) != '\x12' ||
          (((*(unsigned char *)((int)puVar2 + 9) & 8) == 0 &&
           (((((puVar2[0xc] != 0 || (uVar4 = puVar2[1], uVar4 == 0x2c6)) ||
              ((0x315 < puVar2[1] &&
               ((((puVar2[1] < 0x477 && (uVar4 != 0x381)) && (uVar4 != 0x399)) &&
                ((uVar4 != 0x408 && (uVar4 != 0x409)))))))) ||
             (iVar5 = TupHasBranchLabel((TUPLE*)puVar2), iVar5 == 0)) ||
            ((((iVar5 = TupFindNextLabelOrInstr(puVar2), iVar5 == 0 ||
               (*(char *)(iVar5 + 8) != '\x1b')) ||
              (*(int *)(*(int *)(puVar2[10] + 0x18) + 0x33) != iVar5)) &&
             (*(char *)(**(int **)(*(int *)(puVar2[10] + 0x18) + 0x33) + 8) != '\x19')))))))))) {
        uVar6 += CONCAT44(puVar1[0x65],puVar1[100]);
      }
    }
  }
  return uVar6;
}

// 0x10ca73e0 
__declspec(noinline) void __fastcall PogoFgDynInstrDelta(FUNC* f, char* tag)
{
  __int64 after = PogoFgDynamicInstrCount(f);
  if (tag == 0) {
    PogoFgDynInstrDelta_dynBefore = after;
    return;
  }
  PogoWriteLog("OPT:\t%s  Before: %I64d  After: %I64d\n", tag, PogoFgDynInstrDelta_dynBefore, after);
}

// 0x10ca7420 
void __fastcall PogoFgCodeMotion(FUNC* f)
{
  int *piVar1;
  unsigned uVar2;
  int *piVar3;
  int *piVar4;
  int *piVar5;
  int iVar6;
  int iVar7;
  int *piVar8;
  int in_EAX = (int)f; int brt = 0;
  
  piVar1 = (int *)**(unsigned **)(in_EAX + 8);
joined_r0x10ca742f:
  if (piVar1 == (int *)0x0) {
    return;
  }
  if (((((((int *)piVar1[3] != (int *)0x0) && (*(int *)piVar1[3] == 0)) &&
        (iVar6 = brt = *(int *)(piVar1[8] + 0x10), *(char *)(iVar6 + 8) == '\x12')) &&
       ((*(int *)(iVar6 + 0x30) == 0 && (uVar2 = *(unsigned *)(iVar6 + 4), uVar2 != 0x2c6)))) &&
      ((((*(unsigned *)(iVar6 + 4) <= 0x315 || ((0x477 <= *(unsigned *)(iVar6 + 4) || (uVar2 == 0x381)))) || (uVar2 == 0x399)) ||
       ((uVar2 == 0x408 || (uVar2 == 0x409)))))) &&
     (((*(char *)(*(int *)(iVar6 + 0x28) + 8) == '\x04' &&
       (((iVar6 = *(int *)(*(int *)(iVar6 + 0x28) + 0x18), *(char *)(iVar6 + 0x30) == '\x03' &&
         (iVar6 = *(int *)(iVar6 + 0x33), iVar6 != 0)) &&
        (piVar3 = *(int **)(iVar6 + 0x20), piVar3[0x5e] > piVar1[0x5e])))) &&
      (((piVar4 = (int *)*piVar1, piVar4 != piVar3 &&
        (iVar6 = TupFindPrevLabelOrInstr((TUPLE*)iVar6), (*(unsigned char *)(iVar6 + 9) & 1) != 0)) &&
       (iVar6 = TupHasFallThrough((TUPLE*)iVar6), iVar6 == 0)))))) {
    for (iVar6 = piVar3[2]; piVar8 = piVar3, iVar6 != 0; iVar6 = *(int *)(iVar6 + 4)) {
      if ((((uVar2 < 0x316) || (0x476 < uVar2)) ||
          ((uVar2 == 0x381 || (((uVar2 == 0x399 || (uVar2 == 0x408)) || (uVar2 == 0x409)))))) &&
         (iVar7 = TupHasBranchLabel((TUPLE*)brt), iVar7 != 0)) {
        iVar7 = *(int *)(*(int *)(iVar6 + 8) + 0x194);
        if ((iVar7 > piVar1[0x65]) ||
           ((iVar7 >= piVar1[0x65] &&
            (*(unsigned *)(*(int *)(iVar6 + 8) + 400) > (unsigned)piVar1[100])))) goto LAB_10ca7629;
      }
    }
    do {
      if (((*(unsigned char *)(*(int *)(piVar8[8] + 0x10) + 9) & 1) != 0) &&
         (iVar6 = TupHasFallThrough((TUPLE*)*(int *)(piVar8[8] + 0x10)), iVar6 == 0)) goto LAB_10ca75e0;
      piVar8 = (int *)*piVar8;
    } while (piVar8 != (int *)0x0);
    for (piVar8 = (int *)piVar1[1]; piVar8 != (int *)0x0; piVar8 = (int *)piVar8[1]) {
      if (((*(unsigned char *)(*(int *)(piVar8[8] + 0x10) + 9) & 1) != 0) &&
         (iVar6 = TupHasFallThrough((TUPLE*)*(int *)(piVar8[8] + 0x10)), iVar6 == 0)) goto LAB_10ca75e0;
    }
  }
  goto LAB_10ca7629;
LAB_10ca75e0:
  piVar5 = (int *)piVar3[1];
  iVar6 = *piVar8;
  TupMoveRangeBefore((TUPLE*)piVar1[7], (TUPLE*)piVar1[8], (TUPLE*)*(int*)(piVar3[7] + 0x10));
  *piVar1 = (int)piVar3;
  piVar3[1] = (int)piVar1;
  piVar1[8] = piVar3[7];
  *piVar8 = (int)piVar4;
  piVar4[1] = (int)piVar8;
  piVar8[8] = piVar4[7];
  *piVar5 = iVar6;
  *(int **)(iVar6 + 4) = piVar5;
  piVar5[8] = *(int *)(iVar6 + 0x1c);
LAB_10ca7629:
  piVar1 = (int *)*piVar1;
  goto joined_r0x10ca742f;
}

// 0x10ca7640 
void __fastcall PogoFgSplitBlock(BLOCK* from, BLOCK* to, TUPLE* t)
{
  char cVar1;
  unsigned uVar2;
  int iVar3;
  unsigned uVar4;
  unsigned uVar5;
  int in_EAX = (int)from; int unaff_EDI = (int)to; int param_1 = (int)t;
  
  uVar4 = *(unsigned *)(in_EAX + 400);
  uVar5 = *(unsigned *)(in_EAX + 0x194);
  cVar1 = *(char *)(param_1 + 8);
  if (((cVar1 == '\x1a') || (cVar1 == '\x1b')) ||
     (((cVar1 == '\x12' &&
       ((*(int *)(param_1 + 0x30) == 0 && (uVar2 = *(unsigned *)(param_1 + 4), uVar2 != 0x2c6)))) &&
      (((*(unsigned *)(param_1 + 4) <= 0x315 || (((0x477 <= *(unsigned *)(param_1 + 4) || (*(unsigned *)(param_1 + 4) == 0x381)) || (*(unsigned *)(param_1 + 4) == 0x399)))) ||
       ((uVar2 == 0x408 || (uVar2 == 0x409)))))))) {
    for (iVar3 = *(int *)(param_1 + 0x10); iVar3 != 0; iVar3 = *(int *)(iVar3 + 0x10)) {
      if ((*(unsigned char *)(iVar3 + 9) & 1) != 0) {
        if ((*(char *)(iVar3 + 8) == '\x12') &&
           ((((*(int *)(iVar3 + 0x30) != 0 || (uVar2 = *(unsigned *)(iVar3 + 4), uVar2 == 0x2c6)) ||
             ((0x315 < *(unsigned *)(iVar3 + 4) &&
              ((((*(unsigned *)(iVar3 + 4) < 0x477 && (uVar2 != 0x381)) && (uVar2 != 0x399)) &&
               ((uVar2 != 0x408 && (uVar2 != 0x409)))))))) &&
            (iVar3 = *(int *)(iVar3 + 0x20), iVar3 != 0)))) {
          uVar4 = *(unsigned *)(iVar3 + 0x28);
          uVar5 = *(unsigned *)(iVar3 + 0x2c);
        }
        break;
      }
    }
  }
  *(unsigned *)(unaff_EDI + 0x194) = uVar5;
  *(unsigned *)(unaff_EDI + 400) = uVar4;
  *(unsigned char *)(unaff_EDI + 0x17c) = 1;
  return;
}

// 0x10ca7730 
void __fastcall PogoFgSimulateEHFlow(FUNC* f)
{
  int *piVar1;
  int *piVar2;
  int in_EAX = (int)f;
  
  if (FFgEHFlowIsSpecial == 0) {
    for (piVar1 = (int *)**(unsigned **)(in_EAX + 8); piVar1 != (int *)0x0;
        piVar1 = (int *)*piVar1) {
      piVar2 = (int *)piVar1[3];
      if (((piVar2 != (int *)0x0) && (*piVar2 != 0)) &&
         (*(int *)(*(int *)(piVar1[8] + 0x10) + 4) == 0x2c6)) {
        int *p2 = (int *)*(int * volatile *)piVar2;   // c2 re-reads *piVar2 here instead of CSE-ing it
        if (p2[3] != *piVar1) {
          piVar2 = p2;
        }
        piVar2[4] = piVar2[4] | 0x40;
      }
    }
  }
  return;
}

// 0x10ca7780 
void __fastcall PogoFgCreateScaledZeroCounts(FUNC* f, BLOCK* a, BLOCK* b, __int64 n)
{
  int iVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  unsigned *puVar5;
  unsigned uVar6;
  int *piVar7;
  unsigned uVar8;
  int *piVar9;
  int iVar10;
  int *piVar11;
  unsigned *extraout_EDX;
  unsigned *puVar12;
  unsigned __int64 uVar13;
  int param_3 = (int)f; int *param_4 = (int*)a; int *param_5 = (int*)b; unsigned param_6 = (unsigned)n; unsigned param_7 = (unsigned)(n >> 32);
  
  iVar1 = **(int **)(param_3 + 8);
  iVar2 = (*(int **)(param_3 + 8))[1];
  iVar3 = param_4[1];
  if (iVar3 == 0) {
    puVar12 = *(unsigned **)(param_3 + 8);
    *puVar12 = param_4;
    iVar10 = iVar1;
  }
  else {
    uVar8 = (unsigned)FgSplitBlock(f, (BLOCK*)param_4, (TUPLE*)param_4[7]);
    **(unsigned **)(param_3 + 8) = uVar8;
    *(unsigned *)(**(int **)(param_3 + 8) + 0x178) = 0;
    FgAddArc(f, (BLOCK*)**(int **)(param_3 + 8), (BLOCK*)param_4);
    iVar10 = **(int **)(param_3 + 8);
    *(unsigned *)(iVar10 + 4) = 0;
    puVar12 = extraout_EDX;
  }
  iVar4 = *param_5;
  if (iVar4 == 0) {
    *(int **)(*(int *)(param_3 + 8) + 4) = param_5;
  }
  else {
    uVar8 = (unsigned)FgSplitBlock(f, (BLOCK*)param_5, (TUPLE*)*(unsigned *)(iVar4 + 0x1c));
    *(unsigned *)(*(int *)(param_3 + 8) + 4) = uVar8;
    *(unsigned *)(*(int *)(*(int *)(param_3 + 8) + 4) + 0x178) = *(unsigned *)(iVar4 + 0x178);
    FgAddArc(f, (BLOCK*)param_5, (BLOCK*)*(int *)(*(int *)(param_3 + 8) + 4));
    **(unsigned **)(*(int *)(param_3 + 8) + 4) = 0;
  }
  uVar8 = PogoHaveCounts;
  for (puVar12 = (unsigned *)**(unsigned **)(param_3 + 8); puVar12 != (unsigned *)0x0;
      puVar12 = (unsigned *)*puVar12) {
    puVar5 = (unsigned *)puVar12[3];
    PogoHaveCounts = uVar8;
    *(unsigned char *)(puVar12 + 0x5f) = 0;
    for (; puVar5 != (unsigned *)0x0; puVar5 = (unsigned *)*puVar5) {
      *(unsigned char *)(puVar5 + 8) = 0;
    }
    uVar8 = PogoHaveCounts;
  }
  PogoHaveCounts = 0;
  FgWeightFlowGraph(f);
  PogoHaveCounts = uVar8;
  if (iVar3 != 0) {
    piVar11 = *(int **)(param_3 + 8);
    iVar10 = *piVar11;
    *(int *)(iVar10 + 4) = iVar3;
    FgDeleteBlock(f,(BLOCK*)iVar10);
  }
  **(int **)(param_3 + 8) = iVar1;
  if (iVar4 != 0) {
    piVar11 = *(int **)(*(int *)(param_3 + 8) + 4);
    *piVar11 = iVar4;
    FgDeleteBlock(f,(BLOCK*)piVar11);
  }
  *(int *)(*(int *)(param_3 + 8) + 4) = iVar2;
  param_5 = (int *)*param_5;
  for (; param_4 != param_5; param_4 = (int *)*param_4) {
    uVar13 = MUL4(param_4[100],param_4[0x65],param_6,param_7);
    uVar13 = DIV3(uVar13,100000000,0);
    puVar12 = (unsigned *)param_4[3];
    *(unsigned __int64 *)(param_4 + 100) = uVar13;
    for (; puVar12 != (unsigned *)0x0; puVar12 = (unsigned *)*puVar12) {
      uVar13 = MUL4(puVar12[6],puVar12[7],param_6,param_7);
      uVar13 = DIV3(uVar13,100000000,0);
      *(unsigned __int64 *)(puVar12 + 6) = uVar13;
    }
    iVar1 = *(int *)(param_4[8] + 0x10);
    if ((*(char *)(iVar1 + 8) == '\x12') &&
       ((((*(int *)(iVar1 + 0x30) != 0 || (uVar6 = *(unsigned *)(iVar1 + 4), uVar6 == 0x2c6)) ||
         ((0x315 < uVar6 &&
          ((((uVar6 < 0x477 && (uVar6 != 0x381)) && (uVar6 != 0x399)) &&
           ((uVar6 != 0x408 && (uVar6 != 0x409)))))))) && (*(int *)(iVar1 + 4) != 0x2c6)))) {
      iVar1 = *(int *)(iVar1 + 0x20);
      piVar11 = (int *)param_4[3];
      piVar7 = (int *)*piVar11;
      piVar9 = piVar7;
      if (piVar7[3] != *param_4) {
        piVar9 = piVar11;
        piVar11 = piVar7;
      }
      *(int *)(iVar1 + 0x20) = piVar11[6];
      *(int *)(iVar1 + 0x24) = piVar11[7];
      *(int *)(iVar1 + 0x28) = piVar9[6];
      *(int *)(iVar1 + 0x2c) = piVar9[7];
    }
    else if (*(char *)(iVar1 + 8) == '\x14') {
      for (puVar12 = (unsigned *)param_4[3]; puVar12 != (unsigned *)0x0;
          puVar12 = (unsigned *)*puVar12) {
        puVar12[4] = puVar12[4] & 0xfffffffe;
      }
      for (puVar12 = *(unsigned **)(iVar1 + 0x34); puVar12 != (unsigned *)0x0;
          puVar12 = (unsigned *)*puVar12) {
        for (iVar2 = *(int *)(puVar12[5] + 0x10); (iVar2 != 0 && (*(char *)(iVar2 + 8) != '\x1a'));
            iVar2 = *(int *)(iVar2 + 0x10)) {
        }
        for (puVar5 = (unsigned *)param_4[3];
            (puVar5 != (unsigned *)0x0 &&
            (((*(unsigned char *)(puVar5 + 4) & 1) != 0 || (puVar5[3] != *(int *)(iVar2 + 0x20)))));
            puVar5 = (unsigned *)*puVar5) {
        }
        puVar5[4] = puVar5[4] | 1;
        iVar2 = puVar12[7];
        *(unsigned *)(iVar2 + 0x18) = puVar5[6];
        *(unsigned *)(iVar2 + 0x1c) = puVar5[7];
      }
      if (*(int *)(iVar1 + 0x30) != 0) {
        for (iVar2 = *(int *)(*(int *)(iVar1 + 0x30) + 0x10);
            (iVar2 != 0 && (*(char *)(iVar2 + 8) != '\x1a')); iVar2 = *(int *)(iVar2 + 0x10)) {
        }
        for (puVar12 = (unsigned *)param_4[3];
            (puVar12 != (unsigned *)0x0 &&
            (((*(unsigned char *)(puVar12 + 4) & 1) != 0 || (puVar12[3] != *(int *)(iVar2 + 0x20)))));
            puVar12 = (unsigned *)*puVar12) {
        }
        puVar12[4] = puVar12[4] | 1;
        iVar1 = *(int *)(iVar1 + 0x20);
        *(unsigned *)(iVar1 + 0x38) = puVar12[6];
        *(unsigned *)(iVar1 + 0x3c) = puVar12[7];
      }
    }
  }
  return;
}

// 0x10ca7ab0 
void __fastcall PogoFgCreateZeroCountProbabilities(FUNC* f, BLOCK* a, BLOCK* b, __int64 n)
{
  int iVar1;
  int iVar2;
  unsigned *puVar3;
  unsigned uVar4;
  unsigned *puVar5;
  unsigned *puVar6;
  int *piVar7;
  int *piVar8;
  int *piVar9;
  int param_3 = (int)f; int *param_4 = (int*)a; int *param_5 = (int*)b; unsigned param_6 = (unsigned)n; unsigned param_7 = (unsigned)(((unsigned __int64)n) >> 32);
  
  iVar1 = *(int *)(param_3 + 8);
  piVar8 = *(int **)(iVar1 + 0x20);
  iVar2 = param_4[1];
  if (piVar8 == (int *)0x0) {
    piVar8 = (int *)getmem(*(unsigned *)(iVar1 + 0x10),*(unsigned *)(iVar1 + 0x18));
  }
  else {
    *(int *)(iVar1 + 0x20) = *piVar8;
  }
  *piVar8 = *(int *)(iVar2 + 0xc);
  iVar1 = param_4[2];
  piVar8[2] = iVar2;
  piVar8[1] = iVar1;
  piVar8[3] = (int)param_4;
  *(int **)(iVar2 + 0xc) = piVar8;
  param_4[2] = piVar8;
  piVar8[7] = param_7;
  piVar8[4] = 0;
  piVar8[9] = -1;
  *(unsigned char *)(piVar8 + 8) = 1;
  piVar8[6] = param_6;
  puVar3 = (unsigned *)*param_5;
  for (puVar6 = param_4; puVar6 != puVar3; puVar6 = (unsigned *)*puVar6) {
    *(unsigned char *)(puVar6 + 0x5f) = 0;
    iVar1 = *(int *)(puVar6[8] + 0x10);
    if ((*(char *)(iVar1 + 8) == '\x12') &&
       ((((*(int *)(iVar1 + 0x30) != 0 || (uVar4 = *(unsigned *)(iVar1 + 4), uVar4 == 0x2c6)) ||
         ((0x315 < *(unsigned *)(iVar1 + 4) &&
          ((((*(unsigned *)(iVar1 + 4) < 0x477 && (uVar4 != 0x381)) && (uVar4 != 0x399)) &&
           ((uVar4 != 0x408 && (uVar4 != 0x409)))))))) && (*(int *)(iVar1 + 4) != 0x2c6)))) {
      iVar1 = *(int *)(iVar1 + 0x20);
      *(unsigned *)(iVar1 + 0x28) = 0x32;
      *(unsigned *)(iVar1 + 0x2c) = 0;
      *(unsigned *)(iVar1 + 0x20) = 0x32;
      *(unsigned *)(iVar1 + 0x24) = 0;
    }
    for (puVar5 = (unsigned *)puVar6[3]; puVar5 != (unsigned *)0x0;
        puVar5 = (unsigned *)*puVar5) {
      *(unsigned char *)(puVar5 + 8) = 0;
    }
  }
  PogoFgGenCountsRegion(a,b,n);
  iVar1 = *(int *)(param_3 + 8);
  iVar2 = *(int *)(piVar8[2] + 0xc);
  piVar9 = (int *)(piVar8[2] + 0xc);
  while ((iVar2 != 0 && (piVar7 = (int *)*piVar9, piVar7 != piVar8))) {
    iVar2 = *piVar7;
    piVar9 = piVar7;
  }
  *piVar9 = *piVar8;
  piVar9 = (int *)(piVar8[3] + 8);
  iVar2 = *piVar9;
  while ((iVar2 != 0 && (piVar7 = (int *)*piVar9, piVar7 != piVar8))) {
    iVar2 = piVar7[1];
    piVar9 = piVar7 + 1;
  }
  *piVar9 = piVar8[1];
  *piVar8 = *(int *)(iVar1 + 0x20);
  *(int **)(iVar1 + 0x20) = piVar8;
  return;
}

// 0x10ca7c20 
void __fastcall PogoFgRemoveDummyFlow(FUNC* f)
{
  unsigned *puVar1;
  int *piVar2;
  int *piVar3;
  int param_3 = (int)f;
  
  if (FPogoHasScaledInlinee != 0) {
    for (puVar1 = (unsigned *)**(unsigned **)(param_3 + 8); puVar1 != (unsigned *)0x0;
        puVar1 = (unsigned *)*puVar1) {
      piVar2 = *(int **)(puVar1[8] + 0x10);
      if ((piVar2[1] == 0x2c6) && ((*(unsigned char *)((int)piVar2 + 9) & 8) == 0)) {
        piVar3 = (int *)puVar1[3];
        if (piVar3 != (int *)0x0) {
          do {
            if (piVar3[3] == *(int *)(*(int *)(*(int *)(piVar2[10] + 0x18) + 0x33) + 0x20))
            goto LAB_10ca7c75;
            piVar3 = (int *)*piVar3;
          } while (piVar3 != (int *)0x0);
        }
        piVar3 = (int *)0x0;
LAB_10ca7c75:
        GrDeleteEdge(&f->fg->g, (GREDGE*)(piVar3));
        *(int *)piVar2[4] = *piVar2;
        *(int *)(*piVar2 + 0x10) = piVar2[4];
        TupFree(piVar2);
      }
    }
    FgThreadDFOAndFreeDeadCode(f);
  }
  return;
}

// 0x10ca7cb0 
void __fastcall PogoFgCheckCountsAux(FUNC* f, int arg)
{
  unsigned *puVar1;
  unsigned *puVar2;
  unsigned uVar3;
  bool bVar4;
  int *piVar5;
  unsigned uVar6;
  int iVar7;
  int iVar8;
  int iVar9;
  unsigned uVar10;
  int iVar11;
  bool bVar12;
  bool bVar13;
  int *local_14;
  int *param_3 = (int*)f; int param_4 = arg;
  
  if (PogoNoConsistencyCheck != 0) {
    piVar5 = *(int **)param_3[2];
    if (piVar5 != (int *)0x0) {
      do {
        if ((char)piVar5[0x5f] == '\0') {
          PogoCountCheckFailed = 1;
        }
        for (puVar2 = (unsigned *)piVar5[3]; puVar2 != (unsigned *)0x0;
            puVar2 = (unsigned *)*puVar2) {
          if (*(char *)(puVar2 + 8) == '\0') {
            PogoCountCheckFailed = 1;
          }
        }
        piVar5 = (int *)*piVar5;
      } while (piVar5 != (int *)0x0);
    }
    return;
  }
  local_14 = *(int **)param_3[2];
  bVar4 = false;
  if (local_14 != (int *)0x0) {
    do {
        iVar11 = 0;
        for (puVar2 = *(unsigned **)local_14[7]; puVar2 != (unsigned *)0x0;
            puVar2 = (unsigned *)*puVar2) {
          if ((*(unsigned char *)((int)puVar2 + 9) & 1) != 0) {
            if (*(short *)(puVar2 + 5) != 0) {
              LineOffset = (unsigned)*(unsigned short *)(puVar2 + 5);
              LineNumber = param_3[0x11] + LineOffset;
            }
            break;
          }
        }
        if ((char)local_14[0x5f] == '\0') {
          PogoCountCheckFailed = 1;
        }
        iVar9 = local_14[0x65];
        uVar6 = local_14[100];
        if ((iVar9 < 1) && (iVar9 < 0)) {
          bVar4 = true;
        }
        iVar8 = local_14[2];
        uVar10 = 0;
        bVar13 = false;
        if (iVar8 != 0) {
          do {
            if (*(char *)(iVar8 + 0x20) == '\0') {
              PogoCountCheckFailed = 1;
            }
            iVar7 = *(int *)(iVar8 + 0x1c);
            uVar3 = *(unsigned *)(iVar8 + 0x18);
            if ((iVar7 < 1) && (iVar7 < 0)) {
              bVar4 = true;
            }
            if ((*(unsigned char *)(iVar8 + 0x10) & 0x40) == 0) {
              bVar13 = true;
            }
            else if (uVar3 != 0 || iVar7 != 0) {
              PogoCountCheckFailed = 1;
            }
            iVar8 = *(int *)(iVar8 + 4);
            bVar12 = CARRY4(uVar10,uVar3);
            uVar10 = uVar10 + uVar3;
            iVar11 = iVar11 + iVar7 + (unsigned)bVar12;
          } while (iVar8 != 0);
          if (bVar13) {
            iVar8 = (iVar9 - iVar11) - (unsigned)(uVar6 < uVar10);
            if (((iVar8 < 1) && (iVar8 < 0)) && (PogoFirstAnnotation != 0)) {
              PogoNonReturningBlocks = 1;
            }
            if ((((uVar6 != uVar10 || iVar9 - iVar11 != (unsigned)(uVar6 < uVar10)) && (param_4 == 0))
                && (((param_3[0x2b] & 0x140000U) == 0 &&
                    (((*(unsigned *)(*param_3 + 0x20) & 0x1000) == 0 && (PogoNonReturningBlocks == 0)))
                    ))) && ((FIntrinsicBranchRedirection == 0 && (FPogoVCallSpeculation == 0)))) {
              bVar4 = true;
            }
          }
        }
        piVar5 = (int *)local_14[3];
        bVar13 = false;
        uVar10 = 0;
        iVar11 = 0;
        if (piVar5 != (int *)0x0) {
          do {
            if ((char)piVar5[8] == '\0') {
              PogoCountCheckFailed = 1;
            }
            uVar3 = piVar5[6];
            bVar12 = CARRY4(uVar10,uVar3);
            uVar10 = uVar10 + uVar3;
            iVar11 = iVar11 + piVar5[7] + (unsigned)bVar12;
            if ((*(unsigned char *)(piVar5 + 4) & 0x40) == 0) {
              bVar13 = true;
            }
            else if (uVar3 != 0 || piVar5[7] != 0) {
              PogoCountCheckFailed = 1;
            }
            piVar5 = (int *)*piVar5;
          } while (piVar5 != (int *)0x0);
          if (bVar13) {
            iVar8 = local_14[0x5e];
            if (*(int *)((char*)FHasNonReturnCount + iVar8 * 4) == 0) {
              if (*(int *)((char*)FHasOutCount + iVar8 * 4) == 0) goto LAB_10ca7f16;
              uVar6 = *(unsigned *)((char*)BlkOutCount + iVar8 * 8);
              iVar7 = uVar6 - uVar10;
              iVar11 = (*(int *)((char*)BlkOutCount + 4 + iVar8 * 8) - iVar11) - (unsigned)(uVar6 < uVar10);
            }
            else {
              puVar1 = (unsigned *)((char*)BlkNonReturnCount + iVar8 * 8);
              bVar13 = uVar6 < *puVar1;
              uVar6 = uVar6 - *puVar1;
              iVar9 = (iVar9 - *(int *)((char*)BlkNonReturnCount + 4 + iVar8 * 8)) - (unsigned)bVar13;
LAB_10ca7f16:
              iVar7 = uVar6 - uVar10;
              iVar11 = (iVar9 - iVar11) - (unsigned)(uVar6 < uVar10);
            }
            if ((-1 < iVar11) && (((0 < iVar11 || (iVar7 != 0)) && (PogoFirstAnnotation != 0)))) {
              PogoNonReturningBlocks = 1;
            }
            if (((iVar7 != 0 || iVar11 != 0) && (param_4 == 0)) &&
               ((((param_3[0x2b] & 0x140000U) == 0 &&
                 (((*(unsigned *)(*param_3 + 0x20) & 0x1000) == 0 && (FPogoVCallSpeculation == 0)))) &&
                (PogoNonReturningBlocks == 0)))) {
              bVar4 = true;
            }
          }
        }
        local_14 = (int *)*local_14;
      } while (local_14 != (int *)0x0);
      if ((bVar4) && (PogoUsingSweepData == 0)) {
        PogoCountCheckFailed = 1;
      }
  }
  return;
}

