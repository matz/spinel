/* sp_rtconst.h -- constants set by a name only the run gives (lib/sp_rtconst.c).
 *
 * A constant the program writes is a C global of its own. One a
 * `mod.const_set(name, v)` sets under a computed name goes in a table here,
 * by its class or module, beside those: a const_get, const_defined? or
 * constants asks both. A read the source spells (`M::X`, a bare `X`, a
 * literal const_get) is bound at compile time and never asks the table, so
 * a const_set of a name such a read could find raises NotImplementedError,
 * as one of a name the class already holds statically does.
 */
#ifndef SP_RTCONST_H
#define SP_RTCONST_H

#include "sp_types.h"

/* What the source says of a constant's name */
enum {
  SP_RTC_OWN,      /* class cls holds it statically */
  SP_RTC_SCOPE,    /* a read of it looks in cls itself: an outer lexical body */
  SP_RTC_BELOW,    /* ...in cls and its ancestors: the innermost body, or the class a path names */
  SP_RTC_OBJECT,   /* ...in Object and its ancestors last: a bare name */
  SP_RTC_META,     /* ...in the ancestors of a singleton class: a `class << self` body, whose class an extend gives modules */
  SP_RTC_ANY       /* ...in a class not known at compile time */
};
typedef struct { const char *name; int kind; sp_int cls; } sp_RtConstRow;

/* The generated unit's side, one per program */
typedef struct {
  const sp_RtConstRow *rows;   /* sorted by name */
  int nrows;
  sp_bool (*eq)(sp_Class a, sp_Class b);
  sp_bool (*is_object)(sp_Class k);
  sp_bool (*is_module)(sp_Class k);
  sp_PolyArray *(*ancestors)(sp_Class k);
  sp_bool (*boot_name)(const char *name);         /* a top-level constant CRuby defines at boot */
  sp_bool (*builtin_own)(sp_Class k, const char *name);
  sp_bool (*lacks_name)(sp_Class k);
  void (*assign_name)(sp_Class k, const char *name);   /* NULL in a program whose classes all have one */
} sp_RtConstProg;

/* Module#const_set */
void sp_rtconst_set(const sp_RtConstProg *pg, sp_RbVal mod, sp_RbVal name, sp_RbVal v);
/* Does k, or with `inherit` an ancestor ahead of any that holds the name statically, hold `name` in the table? */
sp_bool sp_rtconst_get(const sp_RtConstProg *pg, sp_Class k, const char *name, sp_bool sym, sp_bool inherit, sp_RbVal *out);
/* Module#constants: push k's names (its ancestors' too), but one the list holds */
void sp_rtconst_list(const sp_RtConstProg *pg, sp_PolyArray *a, sp_Class k, sp_bool inherit);
/* ...for a call whose class or inherit flag the emitter does not have: raises where any class holds `name` */
void sp_rtconst_unasked(const sp_RtConstProg *pg, const char *name);
void sp_rtconst_mark(void);

#endif
