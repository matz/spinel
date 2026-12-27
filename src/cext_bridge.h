#ifndef SPINEL_CEXT_BRIDGE_H
#define SPINEL_CEXT_BRIDGE_H
#include "compiler.h"
void desugar_cext_decls(Compiler *c);
void inherit_cext_layouts(Compiler *c);
void register_cext_layouts(Compiler *c);
void cext_resolve_constant(Compiler *c, int call);
int *cext_container_stores(Compiler *c, const char *name, Scope *scope, int *count);
int *cext_ivar_container_stores(Compiler *c, const char *name, int cls, int *count);
int cext_scope(const Compiler *c, int mi);
/* 1 where the program has C extensions and the recorder found each one's host closed (cext-record.rb host_facts):
   a value its C hands back is one it was handed, made, or looked up by a literal name */
int cext_host_closed(const Compiler *c);
#endif
