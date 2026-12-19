// dict.obj: hash tables keyed by pointer-sized values (s_dict_t). c1.dll 0x10a316e0-0x10a318d5, 11 functions
// (8 bodies: AliasHash/PtrHash and the three *Eq are identical code folded to one address).
#include "c1.h"

typedef unsigned int (__fastcall* PFNHASH)(void*);
typedef bool (__fastcall* PFNEQ)(void*, void*);

// 0x10a767c4 hash functions by fnHash_et; 0x10a75f34 equality functions by fnEq_et (both unnamed in the PDB)
static PFNHASH const HashFns[] = { AliasHash, PtrHash, NumericKeyHash };
static PFNEQ const EqFns[] = { AliasEq, PtrEq, NumericKeyEq };

// @ 0x10a316e0
// regs: nBuckets edi, f1 al; life is 0 at every call (LTCG folded it: d->life = 0, ActiveHeaps[0])
NOINL1
s_dict_t* __fastcall DictNew(int nBuckets, lifetime_e life, fnHash_et hash, fnEq_et eq, bool f0, bool f1)
{
    s_dict_t* d = (s_dict_t*)operator new(sizeof(s_dict_t), life);
    d->hash = hash;
    d->eq = eq;
    d->life = life;
    d->nBuckets = (unsigned short)nBuckets;
    d->flag1 = f1;
    d->flag0 = f0;
    d->buckets = (Assoc_t**)operator new(nBuckets * sizeof(Assoc_t*), life);
    d->count = 0;
    return d;
}
INL

// @ 0x10a31750
// regs: key eax, d esi
NOINL
void __fastcall DictAtKeyPutValue(s_dict_t* d, void* key, void* value)
{
    unsigned int bucket = HashFns[d->hash](key) % d->nBuckets;
    Assoc_t* a = DictFindAssoc(d, key, bucket);
    if (a == 0) {
        a = new (d->life) Assoc_t;
        a->key = key;
        a->next = d->buckets[bucket];
        d->buckets[bucket] = a;
        d->count++;
    }
    a->value = value;
}
INL

// @ 0x10a317b0
// regs: key eax, d esi
NOINL
void* __fastcall DictValueAtKey(s_dict_t* d, void* key)
{
    if (d != 0) {
        Assoc_t* a = DictFindAssoc(d, key, HashFns[d->hash](key) % d->nBuckets);
        if (a != 0)
            return a->value;
    }
    return 0;
}
INL

// @ 0x10a317f0
// regs: d eax, key ebx, bucket on the stack
Assoc_t* __fastcall DictFindAssoc(s_dict_t* d, void* key, unsigned int bucket)
{
    PFNEQ eq = EqFns[d->eq];
    for (Assoc_t* a = d->buckets[bucket]; a != 0; a = a->next)
        if (eq(key, a->key))
            return a;
    return 0;
}

// @ 0x10a31830
unsigned int __fastcall AliasHash(void* p)
{
    return ((unsigned int)p >> 2) & 0xfff;
}

// @ 0x10a31830
unsigned int __fastcall PtrHash(void* p)
{
    return ((unsigned int)p >> 2) & 0xfff;
}

// @ 0x10a31840
bool __fastcall AliasEq(void* a, void* b)
{
    return a == b;
}

// @ 0x10a31840
bool __fastcall NumericKeyEq(void* a, void* b)
{
    return a == b;
}

// @ 0x10a31840
bool __fastcall PtrEq(void* a, void* b)
{
    return a == b;
}

// @ 0x10a31850
unsigned int __fastcall NumericKeyHash(void* p)
{
    return (unsigned int)p;
}

// SAClass<Assoc_t,1>::operator new 0x10a31860 is the template in c1.h, instantiated by DictAtKeyPutValue.
