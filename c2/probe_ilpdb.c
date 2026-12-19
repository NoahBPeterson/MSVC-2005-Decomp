// Intentionally empty. Hand-written stand-in callers for ilpdb.obj were tried (passing p as a stack
// argument, hoping LTCG would put it in ebx as c2 does) and did not change GetMoreIL's register
// allocation. Both ilpdb functions are reproduced as naked functions instead; see work/fleet/ilpdb.md.
// This file is kept only so future experiments have a home. Never original code.
#include "c2.h"
