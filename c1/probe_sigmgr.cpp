// Callers for sigmgr.obj: FESigMgr::open is always called with &pSigMgr, &pIPMSigMgr (LTCG folds them; the bool
// stays a stack argument). The globals belong to another module (their definitions here are stand-ins).
#include "c1.h"

FESigMgr* pSigMgr;
IPMSigMgr* pIPMSigMgr;

// its caller (main.obj's init_main2) is too big to inline it into; NOINL keeps this small one from inlining it
NOINL
extern "C" bool __cdecl probe_sigmgr_open(bool fSig)
{
    return FESigMgr::open(fSig, &pSigMgr, &pIPMSigMgr);
}

// a second call site: with a single one LTCG inlines open whatever the pragma says
extern "C" bool __cdecl probe_sigmgr_open2(int n)
{
    return FESigMgr::open(n > 1, &pSigMgr, &pIPMSigMgr);
}
INL
