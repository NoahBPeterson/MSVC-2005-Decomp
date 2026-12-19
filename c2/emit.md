# emit.obj (c2.dll 0x10c08070..0x10c09ce3): COFF object driver

First draft: src/c2/emit.c, all 46 functions in address order, compiling.

Build / check: `python3 tools/ltcg.py c2.dll src/c2/emit.c src/c2/bitvect.c --all-internal`

| VA | function | status |
|---|---|---|
| 10c08070 | WvmMdModuleEnd | MATCH |
| 10c08070 | enop_func | MATCH |
| 10c08070 | enop_pc_ui | MATCH |
| 10c08070 | enop_pcomment | MATCH |
| 10c08070 | enop_psym | MATCH |
| 10c08070 | enop_psym_pc_i_l | MATCH |
| 10c08070 | enop_ul_psym | MATCH |
| 10c08070 | enop_v | MATCH |
| 10c08080 | enop_ul_psym_bool | MATCH |
| 10c08080 | enop_ul_psym_psym | MATCH |
| 10c08080 | enop_ul_psym_us | MATCH |
| 10c08090 | enop_pinitil_psym_psym_i | MATCH |
| 10c080a0 | enop_psym_psym_i_u | MATCH |
| 10c080b0 | add_default_libs | diff |
| 10c081a0 | obj_add_comments | diff |
| 10c08260 | obj_end | diff |
| 10c08320 | to_be_emitted_aux | diff |
| 10c083f0 | to_be_emitted | diff |
| 10c08410 | obj_symbols | diff |
| 10c08480 | EmitClearEmitList | diff |
| 10c084e0 | EmitResetEmitLists | diff |
| 10c08510 | ob_nopsymbol | diff |
| 10c08520 | obj_initializer | diff |
| 10c08690 | obj_comments | MATCH |
| 10c086d0 | obj_ltcg_comments | diff |
| 10c08750 | add_comment | diff |
| 10c08790 | obj_fpo_dbg_table | diff |
| 10c08830 | emit_fpo_record | diff |
| 10c08a20 | db_emit_eh_labels | diff |
| 10c08c40 | db_to_be_emitted | diff |
| 10c08f30 | addsegment | diff |
| 10c08f90 | remove_segment | diff |
| 10c08ff0 | newseg | diff |
| 10c090d0 | newcomdat | diff |
| 10c091c0 | build_predef | diff |
| 10c092e0 | add_sect_completer | diff |
| 10c09370 | build_deadtext_segm | diff |
| 10c09410 | build_septext_segm | diff |
| 10c094b0 | build_septext_segm_comdat | diff |
| 10c09540 | build_Text_seg | diff |
| 10c09590 | build_Symbols_seg | diff |
| 10c095e0 | build_Types_seg | diff |
| 10c09630 | EmitWvmCompressInitRelocs | diff |
| 10c09860 | GetSegmentType | diff |
| 10c09990 | GetSegmentAlign | diff |
| 10c09a60 | obj_start | diff |

14 of 46 MATCH (the 13 no-op writer stubs and obj_comments).

Notes
- Two unnamed functions inside the address range, 0x10c088f0 (an EH-label debug subsection writer, used by db_emit_eh_labels) and 0x10c08ca0 (the COFF pdb_end), are not among the 46 and are only declared (DbgEmitEhLabelSym, FUN_10c08ca0).
- db_emit_eh_labels is condensed: the original inlines a growable buffer and the debug section writer.
- Fields are reached by byte offset (F8/F32/FPTR) because il.h names only the common SSR prefix; globals other than those with a VA comment are named from Ghidra without a VA.
- newseg/newcomdat: newcomdat's group (eax) and selection type (ebx) are hidden register arguments in the original, written as locals here; gz.c's calls use the same prototype.
- Local declarations at the top of emit.c are to be merged into c2.h.
