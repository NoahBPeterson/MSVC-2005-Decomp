// newsym.obj: identifiers for file names (Filename::GetNormalizedIdForFileName: full path, 8.3 short directory,
// cached; GetPersistIdForFileName: full path as given).
// Status: src/c1/newsym.md.
#include "c1.h"
#include <mbctype.h>

#define C1_FILE "newsym.c"

/* local declarations: to merge into the shared headers */
struct Id_t;

// the cache of normalized names: a chained hash table from an Id_t to another Id_t (a DictionaryNoMoveToFront in
// the original; only what is used here)
struct IdBucket {
    IdBucket* m_next;                                // +0x00
    Id_t* m_key;                                     // +0x04
    Id_t* m_value;                                   // +0x08
};
class IdDictionary {
public:
    IdBucket* FindBucket(Id_t* key, bool create);                                          // 0x10a3e960
    unsigned int m_x00;
    unsigned int m_nBuckets;                         // +0x04
    IdBucket** m_buckets;                            // +0x08
};
extern IdDictionary* NormalizedFileNames;                                                  // 0x10a8ad6c

Id_t* __fastcall GetIdForString(char const*);                                              // 0x10a06de0
char* __fastcall FullPath(char* dst, char const* src, unsigned int cb);                    // 0x10a09070
extern "C" int __fastcall UnicodeToUTF8Cch(unsigned short const* src, int cchSrc, char* dst, int cchDst);   // 0x10a19e00

class Filename {
public:
    static Id_t* __fastcall GetNormalizedIdForFileName(unsigned char* name);               // 0x10a59240
    static Id_t* __fastcall GetPersistIdForFileName(unsigned char* name);                  // 0x10a59420
};

// @ 0x10a59240
// regs: name ebx
Id_t* __fastcall Filename::GetNormalizedIdForFileName(unsigned char* name)
{
    char full[784];
    char dirPath[784];
    char drive[8];
    char dir[784];
    char fname[768];
    char ext[788];
    unsigned short wShort[260];
    char shortDir[784];

    Id_t* id = GetIdForString((char*)name);
    IdDictionary* d = NormalizedFileNames;
    for (IdBucket* b = d->m_buckets[((unsigned int)id * 0x19660d + 0x3c6ef35f) % d->m_nBuckets]; b; b = b->m_next) {
        if (b->m_key == id) {
            if (b->m_value)
                return b->m_value;
            break;
        }
    }

    if (!FullPath(full, (char const*)name, 0x30a))
        strcpy_s(full, 0x30a, (char const*)name);
    int oldCodePage = _getmbcp();
    _setmbcp(0);
    _splitpath_s(full, drive, 7, dir, 0x30a, fname, 0x30a, ext, 0x2fe);
    _makepath_s(dirPath, 0x30a, drive, dir, NULL, NULL);
    int cch = (int)strlen(dirPath) + 1;
    wchar_t* wDir = (wchar_t*)HeapManager::ActiveHeaps[LIFE_3].AllocEven((cch * 2 + 3) & ~3);
    UTF8ToUnicodeCch((unsigned char*)dirPath, cch, wDir, cch);
    DWORD n = GetShortPathNameW(wDir, (LPWSTR)wShort, 0x104);
    if (n) {
        UnicodeToUTF8Cch(wShort, n + 1, shortDir, n * 4);
        _makepath_s(full, 0x30a, NULL, shortDir, fname, ext);
    }
    Id_t* result = GetIdForString(full);
    d = NormalizedFileNames;
    d->FindBucket(id, true)->m_value = result;
    _setmbcp(oldCodePage);
    return result;
}

// @ 0x10a59420
// regs: name ebx
Id_t* __fastcall Filename::GetPersistIdForFileName(unsigned char* name)
{
    char full[784];
    char const* p = (char const*)name;

    if (*name != '*') {
        if (!FullPath(full, (char const*)name, 0x30a))
            strcpy_s(full, 0x30a, (char const*)name);
        p = full;
    }
    return GetIdForString(p);
}
