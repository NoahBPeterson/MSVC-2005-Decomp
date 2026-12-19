// Stand-in callers for dict.obj (never scored). Every c1 caller of DictNew passes lifetime 0, which LTCG folded
// into DictNew (it stores 0 and uses ActiveHeaps[0]); pass the constant so our build folds it too.
#include "c1.h"

extern "C" void __cdecl c2root_use(void*);

void __cdecl probe_dict_new(int n, fnHash_et h, fnEq_et e, bool f0, bool f1)
{
    c2root_use(DictNew(n, LIFE_0, h, e, f0, f1));
}
