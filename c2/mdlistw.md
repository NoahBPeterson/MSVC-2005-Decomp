# mdlistw.obj (src/c2/mdlistw.c)

First draft, all 30 functions written (c2.dll cl 14.00.50727.762; MdPrintCodeBytes and WvmMdPrintCodeBytes are one body at 0x10c82410, written once as WvmMdPrintCodeBytes). All compile; 4 MATCH (WvmMdModuleBegin, WvmMdPrintInitSymNameSeg, LiMdWvmListSymbols, LiComdatAttrib).

Build: `python3 tools/ltcg.py c2.dll src/c2/mdlistw.c src/c2/bitvect.c --all-internal`

Local declarations (SSR field overlays for the listing, the MDINIT initializer node, list.obj/p2symtab.obj prototypes, strings' globals) are in the block at the top of mdlistw.c, each naming the header it belongs in. Strings and jump tables were read from c2.dll with a small PE reader.

Inferred (not certain): the exact arguments of WvmMdGetType's callers (LTCG made it take two stack words), WvmMdPrintInitSym's node walk (what the value-node list and the leading alignment node are), the function header fields printed by WvmMdFuncBegin (+0x90 max stack, +0x64 size), WvmMdPrintCallsig's CALLSIG offsets, the opcode tables 0x10d070a4 / 0x10d06844 (named WvmOpName / WvmOpNoImm). WvmMdFuncEnd passes the type name as LiPrint's format string, as the original does.

| VA | function | status |
|---|---|---|
| 10c80200 | WvmMdModuleBegin | MATCH |
| 10c80250 | WvmMdPrintPublic | diff |
| 10c803a0 | WvmMdPrintPublicEntry | diff |
| 10c80420 | WvmMdFuncBegin | diff |
| 10c80790 | WvmMdPrintFormal | diff |
| 10c808c0 | WvmMdPrintSlotLocal | diff |
| 10c809f0 | WvmMdFuncEnd | diff |
| 10c80ae0 | WvmMdPrintSig | diff |
| 10c80e40 | WvmMdGetType | diff |
| 10c80f50 | WvmMdPrintCallsig | diff |
| 10c81020 | WvmMdGetType2 | diff |
| 10c810e0 | WvmMdPrintSegDef | diff (ours 160 bytes vs 408: the segdef hook call convention) |
| 10c81280 | LiMdWvmUndnameComment | diff (aligned 14) |
| 10c812a0 | WvmMdGetSegDirective | diff (strcmp inlined differently) |
| 10c81340 | WvmMdPrintInitSym | diff |
| 10c814c0 | WvmMdPrintInitSymName | diff |
| 10c81550 | WvmMdPrintInitSymNameSeg | MATCH |
| 10c815e0 | WvmMdPrintInit | diff |
| 10c81840 | WvmMdPrintInitData | diff |
| 10c81a90 | WvmMdPrintInitObject | diff |
| 10c81c60 | WvmMdPrintFloatObject | diff |
| 10c81d30 | LiMdWvmListSymbols | MATCH |
| 10c81db0 | WvmMdPrintUninit | diff |
| 10c82030 | WvmMdPrintInstr | diff |
| 10c82410 | MdPrintCodeBytes / WvmMdPrintCodeBytes | diff (aligned 34) |
| 10c824d0 | WvmMdPrintComment | diff |
| 10c82510 | WvmMdPrintOrg | diff (aligned 10) |
| 10c82560 | MdPrintAlign | diff (aligned 10) |
| 10c825b0 | LiComdatAttrib | MATCH |
