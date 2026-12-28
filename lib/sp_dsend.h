/* sp_dsend.h -- the run-time method table of a send by a name the run gives
 * (lib/sp_dsend.c; the tables are the program's, codegen_dsend.c).
 *
 * The program's table holds, per class, a row for each name a send by a
 * run-time name may reach whose answer differs from the superclass's, sorted
 * by symbol, and a second chain for the class methods. sp_dsend_dyn walks the
 * receiver's class up its superclasses to the first row of the name and
 * calls the row's entry with the arguments boxed. A name with no row reaches
 * the program's method_missing of the receiver's class, else the
 * NoMethodError the program's miss function raises.
 */
#ifndef SP_DSEND_H
#define SP_DSEND_H

#include <stdint.h>
#include "sp_types.h"   /* sp_sym */
#include "sp_gc.h"      /* sp_RbVal */

/* flags of a row */
#define SP_DSEND_UNDEF      1   /* no method here: an undef, or none where the superclass has one */
#define SP_DSEND_GUARDED    2   /* present while live() answers a visibility mask (0: absent) */
#define SP_DSEND_NEEDS_SITE 4   /* the send's own case answers it; reaching the table is an error */
#define SP_DSEND_ARITY      8   /* the table checks the count (amin..amax, amax -1 for no bound) */

/* the visibility masks of vis and of live()'s answer */
#define SP_DSEND_PUBLIC    1
#define SP_DSEND_PROTECTED 2
#define SP_DSEND_PRIVATE   4

/* the miss function's why */
#define SP_DSEND_MISS_UNDEFINED 0
#define SP_DSEND_MISS_PRIVATE   1
#define SP_DSEND_MISS_PROTECTED 2
#define SP_DSEND_MISS_SITE      3

struct sp_Proc;
typedef sp_RbVal (*sp_dsend_fn)(sp_RbVal self, int argc, const sp_RbVal *argv, struct sp_Proc *blk, int kwpos);
typedef struct {
  sp_sym sym;
  uint8_t vis;
  uint8_t flags;
  int16_t amin, amax;
  sp_dsend_fn fn;
  int (*live)(void);
} sp_DsendRow;
typedef struct {
  const sp_DsendRow *rows;
  int32_t n;
  int32_t parent;   /* the superclass's index, -1 at the top */
} sp_DsendClass;
typedef struct {
  int32_t ncls;
  const sp_DsendClass *inst;   /* [ncls]: the instance methods */
  const sp_DsendClass *meta;   /* [ncls]: the class methods */
  sp_sym mm_sym;               /* method_missing, (sp_sym)-1 where no class defines one */
  /* raises the NoMethodError (why: SP_DSEND_MISS_*) in the program's words */
  sp_RbVal (*miss)(sp_RbVal recv, sp_sym name, int why);
} sp_DsendTable;

/* The program's table, installed by its sp_tu_init. */
void sp_dsend_install(const sp_DsendTable *t);
/* recv.send(name, *argv, &blk), or public_send with public_only. kwpos as a
   Method call's (1: no keywords, 2: the last argument is the keywords).
   argv is the caller's, rooted. */
/* an OpenStruct's answer to a name none of the program's methods took (lib/sp_poly_cold.c) */
sp_bool sp_OpenStruct_send_missing(sp_RbVal v, sp_sym name, int argc, const sp_RbVal *argv, sp_RbVal *out);
sp_RbVal sp_dsend_dyn(sp_RbVal recv, sp_sym name, int argc, const sp_RbVal *argv, struct sp_Proc *blk, int kwpos, int public_only);

#endif
