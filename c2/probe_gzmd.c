// Stand-in callees for gzmd.obj. Not original code.
//
// RegSym[]: il.h declares `SYM RegSym[]` (incomplete array) and c2data.c defines a one-element copy for the
// full c2score.py link. In this probe give it real storage here so gzmd's register leaves (RegSym[1], RegSym[5],
// ...) resolve to distinct symbols with their proper addresses.
#include "c2.h"
SYM RegSym[256];
