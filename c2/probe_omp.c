// Experimental stand-in callers for omp.obj (not original code).
// An experiment with register-pressure callers for OmpLibHelper, OmpAddSymArg, OmpDoBarrier and
// OmpDoReduction produced byte-identical output to the plain --all-internal build (no convention
// shifted), so the file is intentionally empty: LTCG does not pick the original's custom
// conventions from these stand-ins. See work/fleet/omp.md.
#include "c2.h"
