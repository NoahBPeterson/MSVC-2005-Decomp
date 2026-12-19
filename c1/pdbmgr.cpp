// pdbmgr.obj: PDBManager_t, the front end's handle on the program database (.pdb), its type server, the minimal-rebuild
// engine and the .idb; plus ContribDB, the "/fe/contrib/pch" stream that remembers when each PCH contributor was
// built. Everything goes through mspdb80's interfaces as raw vtable slots. Status: src/c1/pdbmgr.md.
#include "c1.h"

/* local declarations: to merge into the shared headers */

#define C1_FILE "pdbmgr.c"

#define ERRN(n) ((ErrorNumber)(n))
void __cdecl error(ErrorNumber, ...);                                               // 0x10a50590
__declspec(noreturn) void __cdecl fatal(FatalNumber);                               // 0x10a508b0
__declspec(noreturn) void __cdecl fatal_varargs(FatalNumber, ...);                  // 0x10a50900
#define FATALN(n) ((FatalNumber)(n))

struct PchC_s {                                      // only the bytes read here
    unsigned char m_unk00[0x1b];
    bool m_fCompress;                                // +0x1b: open new PDBs with the 'z' (compressed) mode
};
extern PchC_s PchC;                                                                 // 0x10a8b2e8
extern int WarnIsError;                                                             // 0x10ab5dec
extern int Nerrors;                                                                 // 0x10ab5ec0
extern bool fClosePDB;                                                              // 0x10a8cefc
extern char g_pdbName[];                                                            // 0x10a8b33c (the output name)
char* __fastcall FullPath(char* buf, char const* path, unsigned int cb);            // 0x10a09070 (p0io.obj)
void __fastcall UTF8ToUnicodeCch(unsigned char const* utf8, void* wide, int cch, unsigned int cchAlloc);   // (name ours)

// ---- mspdb80
struct PDB;
struct PDBSIG;
extern "C" {
__declspec(dllimport) int __cdecl PDBExportValidateInterface(unsigned long version);
__declspec(dllimport) int __cdecl PDBOpenEx2W(wchar_t const* wszPDB, char const* szMode, long cbPage, long* pec,
                                              wchar_t* wszError, unsigned int cchErrMax, PDB** pppdb);
}

// mspdb80 interface calls: byte offset of the vtable slot (slot = offset / 4); all __thiscall
template<class R> R CallV(void* o, int off)
{ typedef R (__thiscall* F)(void*); return ((F)(*(void***)o)[off / 4])(o); }
template<class R, class A1> R CallV(void* o, int off, A1 a1)
{ typedef R (__thiscall* F)(void*, A1); return ((F)(*(void***)o)[off / 4])(o, a1); }
template<class R, class A1, class A2> R CallV(void* o, int off, A1 a1, A2 a2)
{ typedef R (__thiscall* F)(void*, A1, A2); return ((F)(*(void***)o)[off / 4])(o, a1, a2); }

template<class R, class A1, class A2, class A3> R CallV(void* o, int off, A1 a1, A2 a2, A3 a3)
{ typedef R (__thiscall* F)(void*, A1, A2, A3); return ((F)(*(void***)o)[off / 4])(o, a1, a2, a3); }

// A minimal Buffer / TextBuffer (the front end's growable byte buffer, declared elsewhere): only what ContribDB uses.
class BufferAllocator {
public:
    virtual void* Alloc(unsigned long cb);
    virtual void Free(void* p);                      // +4
    virtual void DeAlloc(unsigned char* p);          // +8
};
class BufferDefaultAllocator : public BufferAllocator { };
class Buffer {
public:
    Buffer();                                                                               // (inlined: zero fields, 0x1000 granule, the default allocator)
    ~Buffer();
    bool Append(unsigned char const* p, long cb);
    bool Reserve(long cb, unsigned char** ppb);
    bool grow(long cb);
    unsigned char* m_start;                          // +0x00
    unsigned char* m_cur;                            // +0x04 (written bytes end here)
    unsigned char* m_end;                            // +0x08
    long m_cbGrow;                                   // +0x0c 0x1000
    bool m_fFailed;                                  // +0x10
    bool m_fReadOnly;                                // +0x11
    unsigned long m_f14;
    unsigned long m_f18;
    BufferAllocator* m_alloc;                        // +0x1c
    long Size() const { return m_cur - m_start; }
protected:
    static BufferAllocator* __fastcall GetDefaultAllocator();                               // (a function-local static guard, see globals)
};

// ---- ContribDB
class ContribDB {
    friend class PDBManager_t;
public:
    static bool __fastcall Open(PDB* pdb, char const* name, ContribDB** ppOut);              // 0x10a5bfb0
    bool Record(char const* path, void const* data, long cb);                               // 0x10a5c540
    bool Query(char const* path, void const** ppData, long* pcb);                           // 0x10a5c6e0
private:
    struct Node {                                    // one recorded contributor (0x10 bytes, malloc)
        Node* m_next;                                // +0x00
        char* m_name;                                // +0x04 full path
        long m_cb;                                   // +0x08
        void* m_data;                                // +0x0c
    };
    struct StreamHeader {                            // the first 0x10 bytes of the stream
        long m_sig;                                  // +0x00 0x1306e64
        long m_count;                                // +0x04
        long m_cbEntries;                            // +0x08 count * 0x10
        long m_cbStrings;                            // +0x0c
    };
    struct StreamEntry {                             // 0x10 bytes
        long m_cbName;                               // +0x00 with the NUL
        long m_offName;                              // +0x04 into the strings
        long m_cbData;                               // +0x08
        long m_offData;                              // +0x0c
    };
    ~ContribDB();                                                                           // 0x10a5c030
    bool loadStream();                                                                      // 0x10a5c090
    bool storeStream();                                                                     // 0x10a5c300
    void* m_stream;                                  // +0x00 the PDB stream
    bool m_fDirty;                                   // +0x04
    Node* m_head;                                    // +0x08
    long m_count;                                    // +0x0c
};
C1_SIZE(ContribDB, 0x10);

// ---- PDBManager_t
class PDBManager_t {
    LTCG_ROOTS;
public:
    bool OpenPDBFile(char* name, PDBSIG* pSig, unsigned long* pAge, long ec, char* mode, bool fQuiet);   // 0x10a5b6c0
    static void __fastcall PdbError(char* name, long ec, unsigned short* msg);              // 0x10a5b8e0
    void CloseNameServer();                                                                 // 0x10a5b980
    bool OpenTypeServer();                                                                  // 0x10a5ba50
    void CloseTypeServer();                                                                 // 0x10a5bb00
    bool OpenMREngine(PDBManager_t& other);                                                 // 0x10a5bc00
    void CloseMREngine(bool fCommit);                                                       // 0x10a5bcc0
    void Cleanup();                                                                         // 0x10a5bdd0
    bool QueryPCHContributor(char const* key, __int64* pVal);                               // 0x10a5beb0
    void RecordPCHContributor(char const* key, __int64 val);                                // 0x10a5bf10
    bool Commit();                                                                          // 0x10a5bf50
    bool CommitPDBFile();                                                                   // 0x10a5c7f0
    char* QueryPDBName(char* buf);                                                          // (pdb.obj)
    bool ClosePDBFile();                                                                    // (pdb.obj)
private:
    bool OpenSomePDB(char* name, PDB** ppdb, bool fQuiet, long cbPage, char* mode, bool fFlag);   // 0x10a5b750
    bool OpenPCHContribDB();                                                                // 0x10a5be30

    PDB* m_pdb;                                      // +0x00 the program database
    void* m_names;                                   // +0x04 its DBI / name server
    void* m_tpi;                                     // +0x08 the type server stream
    void* m_mre;                                     // +0x0c the minimal-rebuild engine (MREngine*)
    void* m_mrePdb;                                  // +0x10 MreToPdb's result
    ContribDB* m_contrib;                            // +0x14
    bool m_fRead;                                    // +0x18 opened read-only
    bool m_fAppend;                                  // +0x19 opened for append
    unsigned char m_pad1a[2];
};
C1_SIZE(PDBManager_t, 0x1c);
extern PDBManager_t* pIDBMgr;                                                       // 0x10a8cef8
extern PDBManager_t TPIMgr;                                                         // 0x10a8cf08

struct MreToPdb {                                    // 6 dwords handed to MREngine::FOpen
    void* m_pdb;                                     // +0x00
    void* m_names;                                   // +0x04
    void* m_tpiPdb;                                  // +0x08
    void* m_tpi;                                     // +0x0c
    unsigned long m_f10, m_f14;
};
bool __fastcall MREngine_FOpen(void** ppmre, MreToPdb* p, bool fCreate, void* reserved);    // MREngine::FOpen (mspdb80 / mre)

// @ 0x10a5b6c0
// regs: this eax, ecx
bool PDBManager_t::OpenPDBFile(char* name, PDBSIG* pSig, unsigned long* pAge, long ec, char* mode, bool fQuiet)
{
    if (!PDBExportValidateInterface(0x131314e))
        fatal(FATALN(0x386));
    if (!OpenSomePDB(name, &m_pdb, fQuiet, ec, mode, false))
        return false;
    if (m_pdb) {
        *(unsigned long*)pSig = 0;
        CallV<void>(m_pdb, 0x50, (unsigned char*)pSig + 4);          // QuerySignature (the GUID)
        if (m_pdb) {
            *pAge = CallV<unsigned long>(m_pdb, 0x14);               // QueryAge
            return true;
        }
    }
    *pAge = 0;
    return true;
}

// @ 0x10a5b750
// regs: this ecx
bool PDBManager_t::OpenSomePDB(char* name, PDB** ppdb, bool fQuiet, long cbPage, char* mode, bool fFlag)
{
    char szMode[0x14];
    wchar_t wszError[0x400];
    long ec;
    m_fAppend = false;
    m_fRead = false;
    if (mode == 0) {
        strcpy_s(szMode, 0x14, PchC.m_fCompress ? "wz" : "w");
    } else {
        strcpy_s(szMode, 0x14, mode);
        if (strchr(szMode, 'r') == 0) {
            if (strchr(szMode, 'a') == 0) {
                strcat_s(szMode, 0x14, PchC.m_fCompress ? "wz" : "w");
            } else {
                m_fAppend = true;
                if (strchr(szMode, 'w') == 0)
                    strcat_s(szMode, 0x14, PchC.m_fCompress ? "wz" : "w");
            }
        } else {
            m_fRead = true;
        }
    }
    unsigned int cch = (unsigned int)strlen(name) + 1;
    wchar_t* wname = (wchar_t*)HeapManager::ActiveHeaps[LIFE_1].AllocEven((cch * 2 + 3) & ~3u);
    UTF8ToUnicodeCch((unsigned char const*)name, wname, cch, cch);
    if (!PDBOpenEx2W(wname, szMode, cbPage, &ec, wszError, 0x400, ppdb) && !fQuiet)
        PdbError(name, ec, (unsigned short*)wszError);
    return *ppdb != 0;
}

// @ 0x10a5b8e0
// regs: name ecx, ec edx, msg on the stack (ret 4)
void __fastcall PDBManager_t::PdbError(char* name, long ec, unsigned short* msg)
{
    switch (ec) {
    case 2:
        fatal_varargs(FATALN(0x3c), name);
    case 3:
    case 4:
    case 0xd:
    case 0xf:
        fatal_varargs(FATALN(0x21), name);
    case 5:
        error(ERRN(0x901), name);
        return;
    case 6:
        error(ERRN(0x902), name);
        return;
    case 10:
        fatal_varargs(FATALN(0x24), name);
    case 0xb:
        fatal_varargs(FATALN(0x33), name);
    case 0x10:
        fatal_varargs(FATALN(0x5c), name);
    default:
        fatal_varargs(FATALN(0x5a), ec, msg);
    }
}

// @ 0x10a5b980
// (the object is always *pIDBMgr)
void PDBManager_t::CloseNameServer()
{
    PDBManager_t* m = pIDBMgr;
    char name[0x314];
    if (m->m_pdb == 0)
        return;
    if (fClosePDB) {
        if (!CallV<int>(m->m_names, 0)) {
            error(ERRN(0x9a7), m->QueryPDBName(name));
        }
        m->m_names = 0;
        if (m->m_mre != 0 || m->m_tpi != 0)
            return;
        m->QueryPDBName(name);
        if (m->ClosePDBFile())
            return;
    } else {
        if (m->m_fRead)
            return;
        if (CallV<int>(m->m_names, 0x18) && m->CommitPDBFile())
            return;
        m->QueryPDBName(name);
    }
    error(ERRN(0x9a7), name);
}

// @ 0x10a5ba50
// (the object is always TPIMgr)
bool PDBManager_t::OpenTypeServer()
{
    char name[0x314];
    if (TPIMgr.m_pdb == 0 || TPIMgr.m_tpi == 0) {
        char const* mode = TPIMgr.m_fRead ? "ri" : (TPIMgr.m_fAppend ? "awi" : "wi");
        if (!CallV<int>(TPIMgr.m_pdb, 0x20, mode, &TPIMgr.m_tpi)) {
            TPIMgr.QueryPDBName(name);
            error(ERRN(0x9a7), name);
            return false;
        }
    }
    return true;
}

// @ 0x10a5bb00
// (the object is always TPIMgr)
void PDBManager_t::CloseTypeServer()
{
    char name[0x314];
    if (TPIMgr.m_pdb == 0)
        return;
    if (fClosePDB) {
        if (!CallV<int>(TPIMgr.m_tpi, 0x20))
            error(ERRN(0x9a7), TPIMgr.QueryPDBName(name));
        TPIMgr.m_tpi = 0;
        if (TPIMgr.m_names != 0 || TPIMgr.m_mre != 0)
            return;
        TPIMgr.QueryPDBName(name);
        if (TPIMgr.ClosePDBFile())
            return;
    } else {
        if (TPIMgr.m_fRead)
            return;
        if (CallV<int>(TPIMgr.m_tpi, 0x24) && TPIMgr.CommitPDBFile())
            return;
        TPIMgr.QueryPDBName(name);
    }
    error(ERRN(0x9a7), name);
}

// @ 0x10a5bc00
bool PDBManager_t::OpenMREngine(PDBManager_t&)
{
    PDBManager_t* m = pIDBMgr;
    MreToPdb p;
    char name[0x314];
    p.m_pdb = m->m_pdb;
    p.m_names = m->m_names;
    p.m_tpiPdb = TPIMgr.m_pdb;
    p.m_tpi = TPIMgr.m_tpi;
    p.m_f10 = 0;
    p.m_f14 = 0;
    if (!MREngine_FOpen(&m->m_mre, &p, true, 0)) {
        m->QueryPDBName(name);
        error(ERRN(0x9a7), name);
        return false;
    }
    CallV<void>(m->m_mre, 0x14, &m->m_mrePdb, TPIMgr.m_tpi);
    return true;
}

// @ 0x10a5bcc0
// regs: fCommit ebx
void PDBManager_t::CloseMREngine(bool fCommit)
{
    PDBManager_t* m = pIDBMgr;
    char name[0x314];
    if (m->m_pdb == 0)
        return;
    if (fClosePDB) {
        int ok = CallV<int>(m->m_mrePdb, 0);
        m->m_mrePdb = 0;
        if (!ok)
            error(ERRN(0x9a7), m->QueryPDBName(name));
        if (!CallV<int>(m->m_mre, 4, fCommit))
            error(ERRN(0x9a7), m->QueryPDBName(name));
        m->m_mre = 0;
        if (m->m_names != 0 || m->m_tpi != 0)
            return;
        m->QueryPDBName(name);
        if (m->ClosePDBFile())
            return;
    } else {
        if (!fCommit || m->m_fRead)
            return;
        if (CallV<int>(m->m_mre, 0x1c) && m->CommitPDBFile())
            return;
        m->QueryPDBName(name);
    }
    error(ERRN(0x9a7), name);
}

// @ 0x10a5bdd0
// regs: this esi
void PDBManager_t::Cleanup()
{
    if (m_mre) {
        CallV<void>(m_mre, 4, 0);
        m_mre = 0;
    }
    if (m_tpi) {
        CallV<void>(m_tpi, 0x20);
        m_tpi = 0;
    }
    if (m_names) {
        CallV<void>(m_names, 0);
        m_names = 0;
    }
    if (m_pdb) {
        CallV<void>(m_pdb, 0x28);
        m_pdb = 0;
    }
}

// @ 0x10a5be30
bool PDBManager_t::OpenPCHContribDB()
{
    char name[0x314];
    if (m_contrib == 0) {
        if (!ContribDB::Open(m_pdb, 0, &m_contrib)) {
            error(ERRN(0x9a7), QueryPDBName(name));
            return false;
        }
    }
    return true;
}

// @ 0x10a5beb0
// regs: this eax, pVal esi
bool PDBManager_t::QueryPCHContributor(char const* key, __int64* pVal)
{
    if (OpenPCHContribDB()) {
        void const* data;
        long cb;
        if (m_contrib->Query(key, &data, &cb)) {
            *pVal = *(__int64 const*)data;
            return true;
        }
        *pVal = 0;
    }
    return false;
}

// @ 0x10a5bf10
// (the object is always TPIMgr)
void PDBManager_t::RecordPCHContributor(char const* key, __int64 val)
{
    if (TPIMgr.OpenPCHContribDB()) {
        if (!TPIMgr.m_contrib->Record(key, &val, 8))
            fatal_varargs(FATALN(0x3c));
    }
}

// @ 0x10a5bf50
// regs: this esi
bool PDBManager_t::Commit()
{
    if (m_pdb == 0 || m_fRead)
        return true;
    if (m_names && !CallV<int>(m_names, 0x18))
        return false;
    if (m_tpi && !CallV<int>(m_tpi, 0x24))
        return false;
    if (m_contrib && !m_contrib->storeStream())
        return false;
    return CallV<int>(m_pdb, 0x24) != 0;
}

// @ 0x10a5bfb0
// regs: pdb edi
bool __fastcall ContribDB::Open(PDB* pdb, char const*, ContribDB** ppOut)
{
    ContribDB* c = (ContribDB*)malloc(0x10);
    if (c == 0)
        fatal(FATALN(0x3c));
    c->m_stream = 0;
    c->m_fDirty = false;
    c->m_head = 0;
    c->m_count = 0;
    if (CallV<int>(pdb, 0x2c, "/fe/contrib/pch", &c->m_stream) && c->loadStream()) {
        *ppOut = c;
        return true;
    }
    c->~ContribDB();
    free(c);
    *ppOut = 0;
    return false;
}

// @ 0x10a5c030
ContribDB::~ContribDB()
{
    Node* n = m_head;
    while (n) {
        Node* next = n->m_next;
        if (n->m_name)
            free(n->m_name);
        if (n->m_data)
            free(n->m_data);
        free(n);
        n = next;
    }
    m_head = 0;
    if (m_stream) {
        CallV<void>(m_stream, 0x18);
        m_stream = 0;
    }
}

// @ 0x10a5c090
bool ContribDB::loadStream()
{
    unsigned long cb = CallV<unsigned long>(m_stream, 0);
    if (cb == 0 || cb > 0x10) {
        m_head = 0;
        m_count = 0;
        m_fDirty = false;
        if (cb == 0)
            return true;
        StreamHeader hdr;
        if (CallV<int>(m_stream, 0x1c, 0, &hdr, 0x10) && hdr.m_sig == 0x1306e64 && hdr.m_count > 0
            && hdr.m_cbEntries == (hdr.m_count << 4)) {
            Buffer entries;
            Buffer strings;
            unsigned char* pe;
            unsigned char* ps;
            if (hdr.m_cbEntries >= 0 && (hdr.m_cbEntries <= entries.m_end - entries.m_cur || entries.grow(hdr.m_cbEntries))
                && entries.Reserve(hdr.m_cbEntries, &pe)
                && CallV<int>(m_stream, 0x1c, 0x10, entries.m_start, hdr.m_cbEntries) && hdr.m_cbStrings >= 0
                && (hdr.m_cbStrings <= strings.m_end - strings.m_cur || strings.grow(hdr.m_cbStrings))
                && strings.Reserve(hdr.m_cbStrings, &ps)
                && CallV<int>(m_stream, 0x1c, 0x10 + hdr.m_cbEntries, strings.m_start, hdr.m_cbStrings)) {
                Node* prev = 0;
                while (m_count < hdr.m_count) {
                    StreamEntry* e = (StreamEntry*)(entries.m_start + m_count * 0x10);
                    Node* n = (Node*)malloc(0x10);
                    if (n == 0)
                        fatal(FATALN(0x3c));
                    n->m_name = new char[e->m_cbName];
                    if (n->m_name == 0)
                        break;
                    n->m_cb = e->m_cbData;
                    n->m_data = new char[e->m_cbData];
                    if (n->m_data == 0) {
                        if (n->m_name)
                            free(n->m_name);
                        break;
                    }
                    memcpy(n->m_name, strings.m_start + e->m_offName, e->m_cbName);
                    memcpy(n->m_data, strings.m_start + e->m_offData, e->m_cbData);
                    n->m_next = 0;
                    if (prev == 0)
                        m_head = n;
                    else
                        prev->m_next = n;
                    m_count++;
                    prev = n;
                }
                if (m_count >= hdr.m_count)
                    return true;
            }
        }
    }
    return false;
}

// @ 0x10a5c300
bool ContribDB::storeStream()
{
    if (!m_fDirty)
        return true;
    if (m_count == 0) {
        if (!CallV<int>(m_stream, 0x20, 0))
            return false;
    } else {
        Buffer entries;
        Buffer strings;
        StreamHeader hdr;
        hdr.m_sig = 0x1306e64;
        hdr.m_count = 0;
        for (Node* n = m_head; n; n = n->m_next) {
            hdr.m_count++;
            StreamEntry e;
            e.m_cbName = (long)strlen(n->m_name) + 1;
            e.m_offName = strings.Size();
            if (!strings.Append((unsigned char const*)n->m_name, e.m_cbName))
                return false;
            e.m_offData = strings.Size();
            e.m_cbData = n->m_cb;
            if (!strings.Append((unsigned char const*)n->m_data, n->m_cb) || !entries.Append((unsigned char const*)&e, 0x10))
                return false;
        }
        hdr.m_cbEntries = entries.Size();
        hdr.m_cbStrings = strings.Size();
        if (!CallV<int>(m_stream, 0xc, &hdr, 0x10) || !CallV<int>(m_stream, 0x10, entries.m_start, hdr.m_cbEntries)
            || !CallV<int>(m_stream, 0x10, strings.m_start, hdr.m_cbStrings))
            return false;
    }
    m_fDirty = false;
    return true;
}

// @ 0x10a5c540
// regs: this ecx, path edx
bool ContribDB::Record(char const* path, void const* data, long cb)
{
    char full[0x30a];
    m_fDirty = true;
    if (FullPath(full, path, 0x30a) == 0)
        strcpy_s(full, 0x30a, path);
    Node* prev = 0;
    for (Node* n = m_head;; prev = n, n = n->m_next) {
        if (n == 0) {
            n = (Node*)malloc(0x10);
            if (n == 0)
                fatal(FATALN(0x3c));
            size_t cch = strlen(full) + 1;
            n->m_name = (char*)malloc(cch);
            if (n->m_name == 0)
                fatal(FATALN(0x3c));
            n->m_cb = cb;
            n->m_data = malloc(cb);
            if (n->m_data == 0)
                fatal(FATALN(0x3c));
            strcpy_s(n->m_name, cch, full);
            memcpy(n->m_data, data, cb);
            n->m_next = 0;
            if (prev == 0)
                m_head = n;
            else
                prev->m_next = n;
            m_count++;
            return true;
        }
        if (strcmp(n->m_name, full) == 0) {
            if (n->m_cb != cb) {
                void* p = malloc(cb);
                if (p == 0)
                    fatal(FATALN(0x3c));
                if (n->m_data)
                    free(n->m_data);
                n->m_data = p;
                n->m_cb = cb;
            }
            memcpy(n->m_data, data, cb);
            return true;
        }
    }
}

// @ 0x10a5c6e0
// regs: this ecx, path edx, pcb edi
bool ContribDB::Query(char const* path, void const** ppData, long* pcb)
{
    char full[0x30a];
    if (FullPath(full, path, 0x30a) == 0)
        strcpy_s(full, 0x30a, path);
    for (Node* n = m_head; n; n = n->m_next) {
        if (strcmp(n->m_name, full) == 0) {
            *ppData = n->m_data;
            *pcb = n->m_cb;
            return true;
        }
    }
    *ppData = 0;
    *pcb = 0;
    return false;
}

// @ 0x10a5c7a0
// regs: out edi
void __fastcall formIDBName(char* out)
{
    char* dot = strrchr(g_pdbName, '.');
    if (dot == 0)
        dot = g_pdbName + strlen(g_pdbName);
    memcpy(out, g_pdbName, dot - g_pdbName);
    memcpy(out + (dot - g_pdbName), ".idb", 4);
}

// @ 0x10a5c7f0
// regs: this edi
bool PDBManager_t::CommitPDBFile()
{
    bool ok = true;
    ContribDB* c = m_contrib;
    if (c) {
        ok = c->storeStream();
        c->~ContribDB();
        free(c);
        m_contrib = 0;
    }
    if ((WarnIsError > 1) + Nerrors == 0 && !m_fRead) {
        if (!CallV<int>(m_pdb, 0x24))
            return false;
    }
    return ok;
}
