/* emit_types.h -- --emit-types, --emit-rbs, --warn-widen, --warn-boxed-builtin,
   --warn-conditional-def diagnostic & artifact reporters (extracted from codegen.c). */
#ifndef SPINEL_EMIT_TYPES_H
#define SPINEL_EMIT_TYPES_H

#include "compiler.h"
#include "sp_buf.h"

void json_escape_into(Buf *b, const char *s);
const char *emit_file_path(Compiler *c, int fid);
int scope_def_line(Compiler *c, Scope *s);
const char *scope_def_file(Compiler *c, Scope *s);
int write_text_file(const char *path, const char *text);
void write_program_report(const char *path, char *text);

/* Spliced-scope tracking for --warn-widen / --emit-types. */
void emit_types_spliced_reset(void);
void emit_types_note_spliced(Compiler *c, int si);
void emit_types_spliced_done(void);
void emit_types_caches_free(void);

/* Reporting entry points called from codegen_program(). */
char *build_rbs_text(Compiler *c);
char *build_types_json(Compiler *c);
void emit_types_warn_early(Compiler *c);
void warn_after_emission(Compiler *c);
void warn_conditional_defs(Compiler *c);
void bb_note_call(Compiler *c, int id);

#endif /* SPINEL_EMIT_TYPES_H */
