// No stand-in callers needed for optdbg.obj.
// Tried a getmem stand-in with an 8-byte-aligned frame (src/c2/probe_pogofg.c style) to restore
// the original's push-ecx pads: it LOST a MATCH (15 -> 14) and would duplicate probe_pogofg.c's
// getmem in the full c2score.py link. Left empty on purpose; see work/fleet/optdbg.md.
