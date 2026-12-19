# p2symtab.obj (p2\\p2symtab.c): first draft

src/c2/p2symtab.c holds all 92 functions of c2.dll p2symtab.obj (0x10bba4c0..0x10bc1500, plus the 6-byte static callback
adaptor at 0x10bbec50) in address order, each with its VA. The front-end symbol table: readsym/getsym, SSR hash tables,
name decoration, segments/COMDATs, library entries, file names, import twins, and the initializer records
(init_values/put_init) with their emit ordering. First draft: every function is written and compiling; byte-matching was
not attempted. No shared header was edited; the block at the top of the file headed "local declarations: to merge into the
shared headers" holds every type, global and prototype (INITIL, COREXT, node types, DECNAMEINFO, feature flags).

Build / check:

    python3 tools/ltcg.py c2.dll src/c2/p2symtab.c src/c2/bitvect.c --all-internal

Result: 92 written, 92 compiling, 10 MATCH (newkey, und_namew, undname_getmem, newsym, SsrInitSymLookup, funcnewlabel,
is_globsym, InitAddToEmitList, SSGetUnameW, RefTIHashTabFunc).

Uncertain / lossy parts (Ghidra output is badly mangled by the custom register conventions):
- Argument order and meaning of several callees in other modules (ModNew, ModOpenPch, newcomdat, to_be_emitted_aux, MscListNew,
  GetCorMethodSym's first arguments) are guesses; their prototypes are local.
- init_values (kind 5 string joining), put_init (sorted insert) and SsrSortInitializerEvalOrder are transliterations of unclear flow.
- SsrInitializeHashLabel: only the "already built" test is written; the hash-building body (658 bytes) is moved to the
  undeclared helper SsrBuildHashLabel and not recovered.
- read_gloil_header's version ladder was rebuilt as a fall-through chain of labels; jump tables (SymnamesCase, SegTypeCase,
  SegComdatKind, SsrBasetypeMap, DecNameInfoTbl) are declared extern, not reproduced.
- c2.h declares namestring2/newnametab with int arguments; they are defined to match.

| va | function | status |
|---|---|---|
| 10bba4c0 | @SsrFindInitializerSeg@4 | diff |
| 10bba520 | @putsym@8 | diff |
| 10bba650 | @SsrFixAaAddressed@4 | diff |
| 10bba720 | @getsym@4 | diff |
| 10bbad30 | @read_015@4 | diff |
| 10bbadc0 | @CreateSsrAlignment@4 | diff |
| 10bbae30 | @read_024@8 | diff |
| 10bbaea0 | @readsym@8 | diff |
| 10bbbd60 | @read_gloil_header@0 | diff |
| 10bbc0a0 | @read_comment@4 | diff |
| 10bbc190 | @newkey@0 | MATCH |
| 10bbc1b0 | @und_namew@8 | MATCH |
| 10bbc1e0 | @und_name_aux@12 | diff |
| 10bbc560 | _undname_getmem | MATCH |
| 10bbc570 | _undname_freemem | diff |
| 10bbc580 | @cxx_undnamew@8 | diff |
| 10bbc5b0 | @cxx_undname_aux@12 | diff |
| 10bbc740 | @share_namestring@8 | diff |
| 10bbc7b0 | @coff_namestring@4 | diff |
| 10bbc820 | @list_segnamestring@4 | diff |
| 10bbc8a0 | @list_namestring@4 | diff |
| 10bbc930 | @namestring2@8 | diff |
| 10bbcc80 | @SsrInitializeHashLabel@4 | diff |
| 10bbcf20 | @SsrLabelHashPut@4 | diff |
| 10bbcf60 | @symnames@12 | diff |
| 10bbd190 | @add_import@4 | diff |
| 10bbd2f0 | @get_nonimport@4 | diff |
| 10bbd330 | @get_import@4 | diff |
| 10bbd360 | @remove_import@4 | diff |
| 10bbd3a0 | @symadd@8 | diff |
| 10bbd410 | @symmove@12 | diff |
| 10bbd450 | @ssr_sizeof@4 | diff |
| 10bbd520 | @SsrFree@4 | diff |
| 10bbd7b0 | @SsrSetAlignment@4 | diff |
| 10bbd800 | @SsrAlignParam@4 | diff |
| 10bbd8c0 | @SsrMapSectionAttributes@12 | diff |
| 10bbdab0 | @SsrBasemap@4 | diff |
| 10bbdb30 | @SsrSegmap@4 | diff |
| 10bbde50 | @newsym@12 | MATCH |
| 10bbdef0 | @dupsym@8 | diff |
| 10bbdfb0 | @symtablook@8 | diff |
| 10bbe110 | @symlookglobal@8 | diff |
| 10bbe170 | @symlooklocal@12 | diff |
| 10bbe1b0 | @symlook@8 | diff |
| 10bbe1f0 | @SsrInitSymLookup@12 | MATCH |
| 10bbe220 | @is_inlocalsymtab@4 | diff |
| 10bbe280 | @newlabel@0 | diff |
| 10bbe310 | @funcnewlabel@4 | MATCH |
| 10bbe330 | @newnametab@32 | diff |
| 10bbe360 | @newnametabwithname@36 | diff |
| 10bbe4f0 | @LookupFilenameString@4 | diff |
| 10bbe5e0 | @insertfilename@16 | diff |
| 10bbe780 | @getfilename@4 | diff |
| 10bbe7c0 | @libname@12 | diff |
| 10bbe910 | @libentry@12 | diff |
| 10bbeb80 | @remove_libentry@4 | diff |
| 10bbebc0 | @foreach_ssr@8 | diff |
| 10bbec60 | @walk_syms_with_context@12 | diff |
| 10bbed10 | @read_initil@0 | diff |
| 10bbed80 | @process_initil@4 | diff |
| 10bbf080 | @init_values@4 | diff |
| 10bbf5c0 | @find_initil@8 | diff |
| 10bbf690 | @put_init@4 | diff |
| 10bbf8c0 | @new_init@4 | diff |
| 10bbf900 | @free_init@4 | diff |
| 10bbf930 | @is_globsym@4 | MATCH |
| 10bbf960 | @is_entrypoint_helper@8 | diff |
| 10bbfa30 | @remove_processed_initializers@8 | diff |
| 10bbfa90 | @initializers_available@4 | diff |
| 10bbfcb0 | @consider_initializer@8 | diff |
| 10bbff70 | @init_object_is_zero@4 | diff |
| 10bc0080 | @identify_initsyms@4 | diff |
| 10bc0110 | @InitAddToEmitList@8 | MATCH |
| 10bc0160 | @InitFindGlobalReadySyms@0 | diff |
| 10bc0280 | @InitMarkReadySymsWasUsed@0 | diff |
| 10bc0370 | @InitBuildReadySymList@4 | diff |
| 10bc0530 | @BinHeaderGetIl@8 | diff |
| 10bc0560 | @ProcessSegmentInits@0 | diff |
| 10bc08c0 | @SsrAddToDynamicInit@4 | diff |
| 10bc0900 | @SsrEmitDelayedInit@0 | diff |
| 10bc0ad0 | @SsrAddInitializerSyms@4 | diff |
| 10bc0c00 | @SsrInitGetFirstSymbolic@4 | diff |
| 10bc0c60 | @SsrSortInitializerEvalOrder@8 | diff |
| 10bc0f50 | @SsrOrderInitializer@0 | diff |
| 10bc0fd0 | @SsrRemoveFromSymList@8 | diff |
| 10bc1000 | @SsrRemoveFromGAllocSymList@8 | diff |
| 10bc1040 | _GetCorMethodSym | diff |
| 10bc1220 | @ReadCorSig@8 | diff |
| 10bc12b0 | @SsrTryAddEntryPredefinedInfo@4 | diff |
| 10bc13e0 | @findsym@4 | diff |
| 10bc14d0 | @SSGetUnameW@4 | MATCH |
| 10bc1500 | @RefTIHashTabFunc@4 | MATCH |
| 10bbec50 | walk_syms_call_adaptor (static) | diff (not matched in the probe) |
