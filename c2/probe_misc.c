// No hand-written stand-in callers are currently used for misc.obj.
// A trial stand-in for MscFindGroup (passing its first argument from a global so
// it arrives in eax) did not change LTCG's register choice: our function kept
// the first argument in ecx. The file is kept empty on purpose; the build
// command does not include it.
