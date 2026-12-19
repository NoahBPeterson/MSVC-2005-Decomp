// mre.obj: MRMgr_t, the front end's glue to mspdb's minimal-rebuild engine (MRE). It opens the IDB (the .idb
// incremental database, a PDB with a name map) and the type server, tells the engine which files are entered and left
// as the preprocessor walks #includes, and stores/restores the engine's dependency blob around the PCH.
// c1.dll 0x10a59480-0x10a599d0, 7 rows. Status: src/c1/mre.md.
#include "c1.h"

#define C1_FILE "mre.c"

/* local declarations: to merge into the shared headers */
struct MREFile;                                      // mspdb's per-file handle
struct PDBSIG;
// mspdb's MRE interface, as the vtable at pIDBMgr->m_mre (+0x10) is called from here
struct IMRE {
    virtual void s0();
    virtual int FileOpen(MREFile** ppFile, wchar_t const* wszOrigin, wchar_t const* wszName);       // +0x04
    virtual int EndCompilation(MREFile* pFile);                                                      // +0x08
    virtual int FileOpenHandle(MREFile** ppFile, wchar_t const* wszName, intptr_t hFile);            // +0x0c
    virtual int FileClose(MREFile* pFile);                                                           // +0x10
    virtual int QueryDependencies(void* pBlob);                                                      // +0x14
    virtual int RestoreDependencies(void* pBlob);                                                    // +0x18
};
class NameMap;
class PDBManager_t {
public:
    class IPDBSession* m_pdb;                        // +0x00 the IDB
    NameMap* m_nameMap;                              // +0x04
    unsigned long m_tpi;                             // +0x08
    bool m_fEngineOpen;                              // +0x0c (nonzero once OpenMREngine has run)
    unsigned char m_pad0d[3];
    IMRE* m_mre;                                     // +0x10
    bool OpenPDBFile(char const* name, PDBSIG* sig, unsigned long* pcbMax, void* pfnCreate, char const*, bool);
    bool OpenTypeServer();
    bool OpenMREngine();
    void CloseMREngine(bool fOk);
};
extern PDBManager_t* pIDBMgr;                        // 0x10a8cef8
extern PDBManager_t TPIMgr;                          // 0x10a8cf08
extern char* szFoName;                               // 0x10a8bd00
extern PDBSIG g_sigIDB;                              // 0x10a8afa0
extern PDBSIG g_sigTPI;                              // 0x10a8af98
extern bool g_fTypeServerOn;                         // 0x10a8b32d
extern void* g_pfnCreateTPI;                         // 0x10a82370
extern char g_szMREErrArg[];                         // 0x10a8b33c (the argument to error 0x9a7)
extern char* g_pMRDeps;                              // 0x10a8ad34 where StoreMRDependencies left the blob
extern char rgchIDBName[];                           // 0x10abc788 szIDBName's static buffer
extern void __fastcall formIDBName(char*);           // 0x10a1c...
extern int __fastcall NameMap_open(IPDBSession* pdb, int fWrite, NameMap** ppnm);     // NameMap::open (mspdb)
extern "C" intptr_t __cdecl _get_osfhandle(int);
extern unsigned short* __fastcall UTF8ToW(char const*, int);

class MRMgr_t {
public:
    struct FileNode {                                // 0x10 bytes, from heap 1
        char const* m_name;                          // +0x00
        MREFile* m_file;                             // +0x04 the engine's handle (0 if none)
        FileNode* m_parent;                          // +0x08 the including file
        bool m_fOpened;                              // +0x0c entered with an open handle
    };
    FileNode* m_top;                                 // +0x00 the file being read

    bool StartCompilation(unsigned char* name);      // 0x10a59480
    bool EndCompilation(bool fOk);                   // 0x10a59610
    bool EnterFile(unsigned char* name, int fd, bool fOpen);   // 0x10a59660
    bool LeaveFile();                                // 0x10a59810
    bool GetCurrentMREFile(MREFile** pp) const;      // 0x10a59860
    bool StoreMRDependencies();                      // 0x10a59880
    bool RestoreMRDependencies();                    // 0x10a599a0
};
extern MRMgr_t* pMRMgr;                              // 0x10a8bd68

static char* szIDBName()
{
    if (rgchIDBName[0] == 0)
        formIDBName(rgchIDBName);
    return rgchIDBName;
}

// @ 0x10a59480
// Opens the IDB (and the type server when debug info goes to one) and the minimal-rebuild engine.
bool MRMgr_t::StartCompilation(unsigned char*)
{
    if (pIDBMgr->m_pdb == 0) {
        unsigned long cbMax = 0x400;
        if (rgchIDBName[0] == 0)
            formIDBName((char*)pIDBMgr);
        if (!pIDBMgr->OpenPDBFile(rgchIDBName, &g_sigIDB, &cbMax, 0, 0, false)
            || !NameMap_open(pIDBMgr->m_pdb, 1, &pIDBMgr->m_nameMap)) {
            if (ExecutionState != 7 && ExecutionState != 6)
                fatal_varargs((FatalNumber)0x53, 0x162, szIDBName(), 0x65, errno);
            return false;
        }
    } else if (pIDBMgr->m_nameMap == 0 && !NameMap_open(pIDBMgr->m_pdb, 1, &pIDBMgr->m_nameMap)) {
        szIDBName();
        fatal_io_CRT((FatalNumber)0x53, 0, 0);
        return false;
    }
    if (g_fTypeServerOn) {
        if (TPIMgr.m_pdb == 0) {
            unsigned long cbMax = 0x400;
            if (!TPIMgr.OpenPDBFile(szIDBName(), &g_sigTPI, &cbMax, g_pfnCreateTPI, 0, false)) {
                szIDBName();
                fatal_io_CRT((FatalNumber)0x53, 0, 0);
                return false;
            }
        }
        if (TPIMgr.m_tpi == 0 && !TPIMgr.OpenTypeServer()) {
            fatal_io_CRT((FatalNumber)0x53, 0, 0);
            return false;
        }
    }
    if (!pIDBMgr->m_fEngineOpen && !pIDBMgr->OpenMREngine()) {
        fatal_io_CRT((FatalNumber)0x53, 0, 0);
        return false;
    }
    return true;
}

// @ 0x10a59610
// regs: fOk in eax
bool MRMgr_t::EndCompilation(bool fOk)
{
    if (!pIDBMgr->m_mre->EndCompilation(pMRMgr->m_top->m_file)) {
        error((ErrorNumber)0x9a7, g_szMREErrArg);
        return false;
    }
    pIDBMgr->CloseMREngine(fOk);
    return true;
}

// @ 0x10a59660
// A file is entered: the first (root) file goes in by name, later ones by handle if the preprocessor has them open.
bool MRMgr_t::EnterFile(unsigned char* name, int fd, bool fOpen)
{
    MRMgr_t* mgr = pMRMgr;
    MREFile* pFile = 0;
    int ok;
    if (mgr->m_top == 0) {
        IMRE* mre = pIDBMgr->m_mre;
        size_t cbFo = strlen(szFoName) + 1;
        wchar_t* wFo = (wchar_t*)HeapManager::ActiveHeaps[3].AllocEven((cbFo * 2 + 3) & ~3u);
        UTF8ToUnicodeCch((unsigned char*)szFoName, (int)cbFo, wFo, (int)cbFo);
        size_t cbName = strlen((char*)name) + 1;
        wchar_t* wName = (wchar_t*)HeapManager::ActiveHeaps[3].AllocEven((cbName * 2 + 3) & ~3u);
        UTF8ToUnicodeCch(name, (int)cbName, wName, (int)cbName);
        ok = mre->FileOpen(&pFile, wName, wFo);
    } else if (fOpen) {
        IMRE* mre = pIDBMgr->m_mre;
        intptr_t h = _get_osfhandle(fd);
        ok = mre->FileOpenHandle(&pFile, (wchar_t*)UTF8ToW((char*)name, 3), h);
    } else {
        ok = 1;
    }
    if (!ok) {
        error((ErrorNumber)0x9a7, g_szMREErrArg);
        return false;
    }
    FileNode* n = (FileNode*)HeapManager::ActiveHeaps[1].AllocEven(0x10);
    if (n == 0) {
        mgr->m_top = 0;
        return true;
    }
    FileNode* parent = mgr->m_top;
    n->m_name = 0;
    n->m_file = pFile;
    n->m_parent = parent;
    n->m_fOpened = fOpen;
    if (parent == 0) {                               // the root: keep a private copy of the name
        size_t cb = strlen((char*)name) + 1;
        char* copy = (char*)HeapManager::ActiveHeaps[1].AllocEven((cb + 3) & ~3u);
        n->m_name = copy;
        strcpy_s(copy, cb, (char*)name);
    } else {
        n->m_name = (char*)name;
    }
    mgr->m_top = n;
    return true;
}

// @ 0x10a59810
bool MRMgr_t::LeaveFile()
{
    MRMgr_t* mgr = pMRMgr;
    if (mgr->m_top->m_file != 0) {
        if (!pIDBMgr->m_mre->FileClose(mgr->m_top->m_file)) {
            error((ErrorNumber)0x9a7, g_szMREErrArg);
            return false;
        }
    }
    mgr->m_top = mgr->m_top->m_parent;
    return true;
}

// @ 0x10a59860
// regs: this in ecx (the out parameter is in eax)
bool MRMgr_t::GetCurrentMREFile(MREFile** pp) const
{
    MREFile* f = pMRMgr->m_top->m_file;
    *pp = 0;
    if (f == 0)
        return false;
    *pp = f;
    return true;
}

// @ 0x10a59880
// Takes a 0x3000-byte snapshot of the engine's dependency state on the lifetime-0 heap.
bool MRMgr_t::StoreMRDependencies()
{
    HeapManager::ActiveHeaps[3].HeapExtend(0x3004);
    void* src = (void*)(intptr_t)pIDBMgr->m_mre->QueryDependencies(0);
    VirtualHeap& h = HeapManager::ActiveHeaps[0];
    char* end = h.m_cur + 0x3004;
    if (h.m_end < end) {
        h.HeapExtend(0x3004);
        end = h.m_cur + 0x3004;
    }
    g_pMRDeps = h.m_cur;
    *(unsigned long*)h.m_cur = 0x3000;
    h.m_cur = end;
    if (src == 0)
        pIDBMgr->m_mre->QueryDependencies(g_pMRDeps);
    else
        memcpy(g_pMRDeps + 4, src, *(unsigned long*)g_pMRDeps);
    return true;
}

// @ 0x10a599a0
bool MRMgr_t::RestoreMRDependencies()
{
    if (!pIDBMgr->m_mre->RestoreDependencies(g_pMRDeps)) {
        error((ErrorNumber)0x9a7, g_szMREErrArg);
        return false;
    }
    return true;
}
