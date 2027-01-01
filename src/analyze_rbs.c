/* analyze_rbs.c -- --rbs advisory seeds, inline RBS annotations (`#:`, `# @rbs`),
   and post-inference seed / --strict-rbs contradiction checking. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "analyze_internal.h"
#include "builtin_names.h"
#include "builtin_ops.h"
#include "call_plan.h"
#include "method_table_check.h"
#include "value_origin.h"
#include "value_pos.h"

/* A signature's token that seeds no type: "-", and "-void" for a return
   declared `void` (rbs_map.c), which says that nobody is to use the value,
   not what it is (Scope.ret_rbs_void). */
static int seed_pins_nothing(const char *tok) { return tok && (sp_streq(tok, "-") || sp_streq(tok, "-void")); }

typedef struct {
  char *ret, *where, *head;
  int from_rbs;
  int pinned_seen;   /* a declaration of it (the first or a later one) that is not a union seed_tok_unpinned leaves to inference */
} SeedFamilyReturn;

typedef struct {
  Scope *s;          /* a method's annotation, or NULL */
  int def_node;      /* its def node, which outlives the Scope pointer */
  int ci;            /* an ivar's class */
  char *ivar;
  char *ret, *params;
  char where[300];   /* FILE:LINE of the annotation */
  char head[300];    /* FILE:LINE:COL, for a warning about it */
} InlinePin;

struct RbsState {
  SeedFamilyReturn *family_returns;
  int family_returns_n;
  InlinePin *inline_pins;
  int n_inline_pins;
  int inline_rbs_bad;
  int seed_bad;
  int range_float_end;
  unsigned char *range_end_reads;  /* by scope, built after inference */
};

static struct RbsState *rbs_state(Compiler *c) {
  if (!c->rbs) c->rbs = (struct RbsState *)sp_xcalloc(1, sizeof(*c->rbs));
  return c->rbs;
}

/* TY_RANGE describes Integer iteration. A Float end survives in Ruby,
   even when inference cannot see the literal at a reader. Collect the
   program-wide possibility and affected scopes together so signature
   emission never has to rescan all calls for each method. */
static struct RbsState *rbs_range_facts(Compiler *c) {
  struct RbsState *rs = rbs_state(c);
  if (rs->range_end_reads) return rs;
  const NodeTable *nt = c->nt;
  rs->range_end_reads = sp_xcalloc((size_t)c->nscopes, 1);
  NT_FOREACH_KIND(nt, NK_RangeNode, id) {
    int hi = nt_ref(nt, id, "right");
    if (hi >= 0 && comp_ntype(c, id) == TY_RANGE && comp_ntype(c, hi) == TY_FLOAT) {
      rs->range_float_end = 1;
      break;
    }
  }
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    const char *name = nt_str(nt, id, "name");
    if (!name) continue;
    int argc;
    if (is_new_name(name) && comp_ntype(c, id) == TY_RANGE) {
      const int *av = nt_call_args(nt, id, &argc);
      if (argc >= 2) {
        TyKind hi = comp_ntype(c, av[1]);
        if (hi == TY_FLOAT || hi == TY_POLY) rs->range_float_end = 1;
      }
    }
    /* A direct Float answer is already precise. minmax exposes the
       endpoint in a pair, whereas last(n) and max(n) select elements. */
    if (!is_range_end_value(name) && !is_minmax_pair(name)) continue;
    int recv = nt_ref(nt, id, "receiver");
    nt_call_args(nt, id, &argc);
    if (argc || recv < 0 || comp_ntype(c, recv) != TY_RANGE || comp_ntype(c, id) == TY_FLOAT) continue;
    const Scope *owner = comp_scope_of(c, id);
    if (owner) rs->range_end_reads[owner->idx] = 1;
  }
  return rs;
}

int an_rbs_range_may_end_float(Compiler *c) {
  return rbs_range_facts(c)->range_float_end;
}

int an_rbs_range_result_uncertain(Compiler *c, const Scope *s) {
  const struct RbsState *rs = rbs_range_facts(c);
  return rs->range_float_end && rs->range_end_reads[s->idx];
}

/* ---- --rbs advisory type seeds ----
   spinel_rbs_extract emits line-oriented seeds, read from the file named by
   g_opt_rbs_seed. Before the fixpoint we pin the named params / returns /
   ivars to the seeded type; guards at the inference write sites then keep the
   fixpoint from widening a pinned slot (legacy "RBS wins" semantics). Type
   tokens with no precise C kind (poly*, sym_array, obj_X_ptr_array, unknown
   classes) are skipped, so a seed never makes inference worse. Entirely inert
   when g_opt_rbs_seed is unset -- the normal compile path is unchanged. */

static int seed_class_index(Compiler *c, const char *name);
/* The thread classes a value of has a kind of its own (a Queue, a Mutex, a
   ConditionVariable), under their names or Thread's (`Thread::Mutex`) */
static TyKind seed_thread_kind(const char *name) {
  if (!strncmp(name, "Thread::", 8) && is_thread_class_name(name + 8)) name += 8;
  if (is_queue_class_name(name)) return TY_QUEUE;
  if (sp_streq(name, "Mutex") || (sp_streq(name, "Monitor") && sp_feature_enabled("monitor"))) return TY_MUTEX;
  if (sp_streq(name, "ConditionVariable")) return TY_CONDVAR;
  return TY_UNKNOWN;
}
/* builtin_value_kind of a seed's class name, and the thread classes' */
static TyKind seed_builtin_kind(const char *name) {
  TyKind t = builtin_value_kind(name);
  return t != TY_UNKNOWN ? t : seed_thread_kind(name);
}

/* Set by parse_seed_type when the token carried RBS's trailing `?`. An int or
   float pin keeps the unboxed kind and holds its nil beside the value (an
   oint), so every site that BOXES such a slot has to know -- otherwise the
   nil goes out as an ordinary number (a Hash key that misses a literal nil,
   #3493).
   Recorded here because the '?' is gone by the time the type is returned. */
static int seed_obj_array_class(Compiler *c, const char *tok);
static int seed_nested_array_req(const char *tok);
/* class_builtin_parent is declared in compiler.h. */

/* objunion_A|B (`A | B`, with a trailing '?' for `(A | B)?`): the slot
   holds an object of one of those classes. Where they are all the program's
   own plain classes under one class of it (cls_family_base), the type pins
   nothing and the slot keeps its inferred type, as the same slot with no
   declaration does: inference joins it at that base where its uses allow,
   and boxes it where they do not. Any other union is the boxed value it
   always was (#1255), nilable as poly? was. */
static int g_union_as_poly;   /* read every objunion_ token as master's poly (seed_family_return_agrees) */
static TyKind seed_union_type(Compiler *c, const char *list, int *nilable_out, int *unpinned_out) {
  /* (the '?' first, so every way out below keeps it; a token is under 120
     bytes, so it has fewer members than cls holds) */
  size_t end = strlen(list);
  if (end > 0 && list[end - 1] == '?') { end--; if (nilable_out) *nilable_out = 1; }
  int cls[64], n = 0;
  const char *p = list, *stop = list + end;
  for (;;) {
    const char *e = memchr(p, '|', (size_t)(stop - p));
    size_t l = e ? (size_t)(e - p) : (size_t)(stop - p);
    char nm[128];
    if (l == 0 || l >= sizeof nm || n == (int)(sizeof cls / sizeof cls[0])) return TY_POLY;
    memcpy(nm, p, l); nm[l] = '\0';
    int ci = seed_class_index(c, nm);
    if (ci < 0) return TY_POLY;
    cls[n++] = ci;
    if (!e) break;
    p = e + 1;
  }
  if (g_union_as_poly || cls_family_base(c, cls, n) < 0) return TY_POLY;
  if (unpinned_out) *unpinned_out = 1;
  return TY_UNKNOWN;
}

/* A nested array declares an Array for strict checks without pinning the
   representation chosen by narrow_object_arrays. Other unpinned types use 1. */
enum { SEED_UNPINNED_TABLE = 2 };

static TyKind parse_seed_type(Compiler *c, const char *tok, int *nilable_out, int *unpinned_out) {
  if (nilable_out) *nilable_out = 0;
  if (unpinned_out) *unpinned_out = 0;
  if (!tok || !*tok) return TY_UNKNOWN;
  if (!strncmp(tok, "objunion_", 9)) return seed_union_type(c, tok + 9, nilable_out, unpinned_out);
  size_t n = strlen(tok);
  char buf[128];
  if (n >= sizeof buf) return TY_UNKNOWN;
  memcpy(buf, tok, n + 1);
  /* A trailing '?' is RBS's nilable form (`Integer?`, `bool?`). Pinning it to
     the base type is right only where that type's C slot still has a way
     to spell nil: a pointer kind (string too) uses NULL, and int / float
     hold a nil flag beside the value (an oint) every nil? / to_s / boxing
     site already tests for. `sp_bool` and `sp_sym` have none -- 0 is
     `false`, and symbol 0 is a real symbol -- so a `bool?` / `Symbol?` pin
     has nowhere to put nil and collapses it onto false / :"" (#3412). Those
     pin to the tagged union, which is what `bool | nil` means anyway. */
  int nilable = 0;
  if (n > 0 && buf[n - 1] == '?') { buf[--n] = '\0'; nilable = 1; if (nilable_out) *nilable_out = 1; }
  if (sp_streq(buf, "int"))    return TY_INT;
  if (sp_streq(buf, "float"))  return TY_FLOAT;
  if (sp_streq(buf, "string") || sp_streq(buf, "str")) return TY_STRING;
  if (sp_streq(buf, "symbol") || sp_streq(buf, "sym")) return nilable ? TY_POLY : TY_SYMBOL;
  if (sp_streq(buf, "bool"))   return nilable ? TY_POLY : TY_BOOL;
  /* `singleton(X)` and unions of them: a Class value, which has no nil of
     its own, so the nilable form is the boxed one */
  if (sp_streq(buf, "class"))  return nilable ? TY_POLY : TY_CLASS;
  if (sp_streq(buf, "nil"))    return TY_NIL;
  if (sp_streq(buf, "void"))   return TY_VOID;
  /* heterogeneous unions map to the bare poly tag (#1255); accepting the
     token pins the slot to sp_RbVal instead of silently dropping the seed */
  if (sp_streq(buf, "poly"))   return TY_POLY;
  if (sp_streq(buf, "int_array"))    return TY_INT_ARRAY;
  if (sp_streq(buf, "float_array"))  return TY_FLOAT_ARRAY;
  if (sp_streq(buf, "str_array"))    return TY_STR_ARRAY;
  /* the extractor emits poly_array for Array[T-outside-subset] (its header
     documents it), but this parser never accepted it -- those seeds were
     silently dropped */
  if (sp_streq(buf, "poly_array"))   return TY_POLY_ARRAY;
  if (sp_streq(buf, "str_int_hash"))   return TY_STR_INT_HASH;
  if (sp_streq(buf, "str_str_hash"))   return TY_STR_STR_HASH;
  if (sp_streq(buf, "int_int_hash"))   return TY_INT_INT_HASH;
  if (sp_streq(buf, "int_str_hash"))   return TY_INT_STR_HASH;
  if (sp_streq(buf, "sym_poly_hash"))  return TY_SYM_POLY_HASH;
  if (sp_streq(buf, "str_poly_hash"))  return TY_STR_POLY_HASH;
  if (sp_streq(buf, "poly_poly_hash")) return TY_POLY_POLY_HASH;
  /* Nor is a nested table (`Array[Array[Float]]`): see seed_nested_array_req.
     The slot keeps its inferred type, and the signature's other types still
     pin. */
  if (seed_nested_array_req(buf)) { if (unpinned_out) *unpinned_out = SEED_UNPINNED_TABLE; return TY_UNKNOWN; }
  if (!strncmp(buf, "obj_", 4)) {
    /* the full seed matcher, not a bare table lookup: an obj_ token names a
       class the same way a `class` seed line does (module-nested leaf,
       collision-renamed form), and must match the same set */
    /* obj_X_ptr_array (`Array[X]`) is not a pin: see seed_obj_array_class.
       An Array of one class exists only once narrow_object_arrays decides
       it, so the slot keeps its inferred type, and an inline signature
       naming it still pins its other types (it dropped them all). */
    if (seed_obj_array_class(c, buf) >= 0) { if (unpinned_out) *unpinned_out = 1; return TY_UNKNOWN; }
    int ci = seed_class_index(c, buf + 4);
    /* A module names no object layout: its methods exist only as copies in
       its includers, and a value of the module type is one of them. It is
       the boxed value, as a union of the includers would be (#7169). */
    if (ci >= 0 && comp_class_is_module(c, &c->classes[ci])) return TY_POLY;
    /* A builtin the program reopens is a class of the program, but its
       values are still the builtin's: a Time is Spinel's by-value Time, not
       an object of the reopen. The kind is the one `self` has in the reopen,
       and a nilable one with no nil of its own (a struct) is the boxed value. */
    /* A builtin the program does not reopen names that kind as well
       (`Time`, `File`, `Errno::ENOENT`). */
    TyKind t = ci >= 0 && is_builtin_reopen(c->classes[ci].name) ? infer_builtin_self(c, ci)
             : ci < 0 ? seed_builtin_kind(buf + 4) : TY_UNKNOWN;
    /* The type names every value of its class, so a kind that holds only
       some of them pins nothing and the slot keeps its inferred type:
       TY_RANGE is the Integer Range (a Float or a String one is another
       kind), and TY_EXCEPTION is not an exception class of the program's
       own (`class MyError < StandardError`). Boxing would do for both but
       a Range's box is a copy, so `equal?` would stop answering true. */
    if (t == TY_RANGE || t == TY_EXCEPTION) { if (unpinned_out) *unpinned_out = 1; return TY_UNKNOWN; }
    /* nor the program's own exception class: its instances are exceptions
       too (TY_EXCEPTION, what `rescue MyError => e` binds), not objects of
       a struct the pin would lay out */
    if (ci >= 0 && class_is_exc_subclass(c, ci)) { if (unpinned_out) *unpinned_out = 1; return TY_UNKNOWN; }
    if (t != TY_UNKNOWN) {
      const TyTraits *tr = ty_traits_of(t);
      /* (a nilable Queue, Mutex or ConditionVariable is the boxed value too:
         their methods read the handle with no test for the NULL their slot
         holds nil as, and the box answers nil's NoMethodError) */
      int thread_kind = t == TY_QUEUE || t == TY_MUTEX || t == TY_CONDVAR;
      return nilable && ((tr && !tr->null_is_nil) || thread_kind) ? TY_POLY : t;
    }
    return ci >= 0 ? ty_object(ci) : TY_UNKNOWN;
  }
  return TY_UNKNOWN;
}

/* `Array[Vec]` arrives as obj_Vec_ptr_array: the homogeneous pointer array
   narrow_object_arrays derives from the uses. It cannot be pinned the way a
   scalar seed is -- the unboxed form has emitters for only a few operations
   (index, push, length, ...), and a pin on a slot that is also iterated or
   handed out would leave codegen with no arm -- so the ivar seed arm records
   it as a request the pass answers, and every other arm drops it as before
   (#4444). Answers the element class, or -1 for any other token. */
/* Nested Integer, Float and String arrays arrive as *_array_array. Like obj_X_ptr_array they name a kind only
   narrow_object_arrays produces, so they are requests rather than pins -- and
   here the distinction is not a nicety. parse_seed_type would have to answer
   TY_POLY_ARRAY for them (the tags map to no scalar kind), which PINS the ivar,
   and a pinned ivar is skipped by the very pass that would have narrowed it: a
   correct declaration made the program slower, silently. Answers the request,
   or 0 for any other token. */
static int seed_nested_array_req(const char *tok) {
  if (!tok) return 0;
  if (sp_streq(tok, "int_array_array"))   return SEED_OA_INT_TABLE;
  if (sp_streq(tok, "float_array_array")) return SEED_OA_FLT_TABLE;
  if (sp_streq(tok, "str_array_array"))   return SEED_OA_STR_TABLE;
  return 0;
}

static int seed_obj_array_class(Compiler *c, const char *tok) {
  size_t n = tok ? strlen(tok) : 0;
  char buf[128];
  if (n < 15 || n >= sizeof buf || strncmp(tok, "obj_", 4) != 0) return -1;
  memcpy(buf, tok, n + 1);
  if (!sp_streq(buf + n - 10, "_ptr_array")) return -1;
  buf[n - 10] = '\0';
  return seed_class_index(c, buf + 4);
}

/* Build ci's fully-qualified name as `Outer_Inner_Leaf` -- the module path
   joined with `_`, matching a seed's `Outer::Inner::Leaf` with `_` put
   between its segments (seed_class_index, past its Ruby path lookup). The
   compiler's class table stores only the leaf name (e.g. `Flash`) plus an
   enclosing_class link, so a qualified seed name needs this to match. */
static void class_qualified_name(Compiler *c, int ci, char *out, size_t cap) {
  int chain[64];
  int n = 0;
  for (int x = ci; x >= 0 && n < (int)(sizeof chain / sizeof chain[0]);
       x = c->classes[x].enclosing_class)
    chain[n++] = x;
  /* A link elab_prov_apply qualified (`Mod__Leaf`) already embeds its
     full enclosing path in its stored name; prepending its enclosers again
     would duplicate the module prefix (`Red::Base::Inner` with a renamed
     `Red__Base` link would reconstruct as `Red_Red__Base_Inner`, which no
     extractor-emitted seed name can match). Start at the outermost renamed
     link instead. */
  int start = n - 1;
  for (int i = n - 1; i >= 0; i--) {
    const char *nm = c->classes[chain[i]].name;
    if (nm && strstr(nm, "__")) { start = i; break; }
  }
  size_t j = 0;
  for (int i = start; i >= 0; i--) {
    const char *nm = c->classes[chain[i]].name;
    if (!nm) continue;
    if (j && j + 1 < cap) out[j++] = '_';
    for (const char *p = nm; *p && j + 1 < cap; p++) out[j++] = *p;
  }
  /* The loop only advances j while j + 1 < cap, so j < cap here. */
  if (cap) out[j] = '\0';
}

/* Class index for a seed `class` line, normalizing `::` to the `_` form used
   in the compiler's class table. -1 if no such user class. */
/* Equal with every run of consecutive underscores treated as one (see the
   fallback in seed_class_index). */
static int seed_name_und_eq(const char *a, const char *b) {
  while (*a && *b) {
    if (*a == '_' && *b == '_') {
      while (*a == '_') a++;
      while (*b == '_') b++;
      continue;
    }
    if (*a != *b) return 0;
    a++; b++;
  }
  return *a == '\0' && *b == '\0';
}

static int seed_class_index(Compiler *c, const char *name) {
  /* a Ruby path (top-level or nested) names its class directly */
  if (name) { int rp = comp_class_at_ruby_path(c, name); if (rp >= 0) return rp; }
  char buf[256];
  size_t j = 0;
  for (const char *p = name; *p && j < sizeof buf - 1; ) {
    if (p[0] == ':' && p[1] == ':') { buf[j++] = '_'; p += 2; }
    else buf[j++] = *p++;
  }
  buf[j] = '\0';
  /* A native class declared under a qualified name (`native_struct
     "IO::Buffer"`) is keyed by its leaf with no enclosing link; its Ruby
     name keeps the path. Match that name in the `_` form. */
  for (int i = 0; i < c->nclasses; i++) {
    const ClassInfo *k = &c->classes[i];
    const char *rn = k->is_native_class && k->enclosing_class < 0 ? class_ruby_name(c, i) : NULL;
    if (!rn || !strstr(rn, "::")) continue;
    char und[256];
    size_t r = 0;
    for (const char *p = rn; *p && r < sizeof und - 1; ) {
      if (p[0] == ':' && p[1] == ':') { und[r++] = '_'; p += 2; }
      else und[r++] = *p++;
    }
    und[r] = '\0';
    if (sp_streq(und, buf)) return i;
  }
  /* A module-nested class (`module M; class C`) is stored under its leaf name
     `C` with enclosing_class = M, but the extractor emits the qualified
     `M_C`. Match against each class's reconstructed qualified name so the
     seed's ivar/method types are not silently dropped. */
  for (int i = 0; i < c->nclasses; i++) {
    char qn[256];
    class_qualified_name(c, i, qn, sizeof qn);
    if (sp_streq(qn, buf)) return i;
  }
  /* Last resort: compare with underscore runs collapsed on both sides.
     elab_prov_apply renames a colliding leaf to the `Mod__Leaf`
     (double-underscore) form -- stored as the class's own name, with the
     enclosing-module link intact -- while the extractor's path join is a
     single underscore (`Mod_Leaf`), so no exact form above can match and
     the seeds for exactly the collision-prone classes were silently
     dropped. Compare both the stored name (renamed classes) and the
     reconstructed qualified name (renamed classes nested deeper) with
     underscore runs collapsed. A fallback only: it can never shadow an
     exact match. */
  for (int i = 0; i < c->nclasses; i++) {
    if (c->classes[i].name && seed_name_und_eq(c->classes[i].name, buf)) return i;
    char qn[256];
    class_qualified_name(c, i, qn, sizeof qn);
    if (seed_name_und_eq(qn, buf)) return i;
  }
  return -1;
}

static Scope *find_method_scope(Compiler *c, int class_id, const char *name, int is_cmethod) {
  for (int si = an_scopes_named_first(c, name); si >= 1; si = an_scopes_named_next(c, name, si)) {
    Scope *s = &c->scopes[si];
    if (s->class_id != class_id) continue;
    if (!!s->is_cmethod != !!is_cmethod) continue;
    if (s->name && sp_streq(s->name, name)) return s;
  }
  return NULL;
}

int class_ivar_pinned(ClassInfo *ci, const char *name) {
  for (int i = 0; i < ci->n_rbs_pin_ivars; i++)
    if (sp_streq(ci->rbs_pin_ivars[i], name)) return 1;
  return 0;
}

/* Drop an --rbs ivar pin (a layout conflict with an ancestor demoted it;
   see the cast-compatibility note in inherit_members). */
void class_unpin_ivar(ClassInfo *ci, const char *name) {
  for (int i = 0; i < ci->n_rbs_pin_ivars; i++) {
    if (sp_streq(ci->rbs_pin_ivars[i], name)) {
      free(ci->rbs_pin_ivars[i]);
      ci->rbs_pin_ivars[i] = ci->rbs_pin_ivars[--ci->n_rbs_pin_ivars];
      return;
    }
  }
}

/* A seed declares the Ruby type, not the C form (#8925). A Hash whose keys
   inference boxes (`{[s, 1][0] => 1}`, an sp_PolyPolyHash) has no
   conversion into a Hash the seed keys by one class (`Hash[String,
   Integer]`, an sp_StrIntHash): the store was refused, and a return did not
   compile. The seed of a slot such a Hash reaches gives way, and the slot
   takes the form its values give it, as it does with no seed. Where the
   emitter would convert such a Hash into the seed's (a Symbol-keyed
   parameter, a poly-valued return), the conversion is a copy, so a change
   through one name would not be seen through the other: those give way too.
   So does a `Hash[untyped, untyped]` seed (an sp_PolyPolyHash) reached by a
   Hash inference keys by one class: widening it is the same copy, refused
   for a Hash the program keeps filling (`@form = fields`, then
   `fields[k] = v`), though any Hash is what the seed declares. */
static int seed_form_gives_way(TyKind seed, TyKind val) {
  if (!ty_is_hash(seed) || !ty_is_hash(val) || seed == val) return 0;
  return seed == TY_POLY_POLY_HASH || val == TY_POLY_POLY_HASH;
}

/* A String-keyed Hash can hold the declared values in boxes. Keep the
   caller's Hash so a write through the parameter reaches the caller. */
static int seed_boxed_values_give_way(TyKind seed, TyKind val) {
  return (seed == TY_STR_INT_HASH || seed == TY_STR_STR_HASH) && val == TY_STR_POLY_HASH;
}

/* A box written into an ivar, or answered by a return, the seed gives a
   container of one form: the box may hold a Hash with boxed keys (a parameter
   whose seed gave way to one, a method whose Hash did), or an Array of mixed
   values that holds only the seed's kind (`[1, "s"].select { ... }` under
   `Array[Integer]`), and the store would unbox it into a copy of the seed's
   form: another object, which a change through one name does not reach. The
   slot takes the box instead (#9692: a container seed keeps the object and
   checks its class). */
static int seed_box_gives_way(TyKind seed, TyKind val) {
  return val == TY_POLY && ((ty_is_hash(seed) && seed != TY_POLY_POLY_HASH) ||
                            (ty_is_array(seed) && seed != TY_POLY_ARRAY));
}

/* A box reaching a parameter or a return the seed keys by Symbols: the box
   may hold a Hash with boxed keys (a Hash read out of an Array of mixed
   values), and unboxing it into the seed's form would rebuild it reading
   each key as a Symbol, whatever it is. The slot takes the box. */
static int seed_symkey_box_gives_way(TyKind seed, TyKind val) {
  return seed == TY_SYM_POLY_HASH && val == TY_POLY;
}

/* A box reaching a parameter or a return the seed declares Integer: the
   box may hold an Integer past the machine word (`[2**70, "s"].first`),
   which is an Integer as the seed says but which the word slot cannot
   hold, and unboxing it raised RangeError where CRuby goes on with it. The
   slot takes the box. (An ivar's pin gives way in a program that makes a
   Bignum, ivar_int_pin_box_gives_way, and else keeps its checked store, as
   does a method a host calls through its C signature, an --ext-entry or an
   --ext-class method: the body boxes, and the value is converted at the
   boundary, raising as CRuby's conversion does.) */
static int seed_int_box_gives_way(TyKind seed, TyKind val) {
  /* (the Bignum slot an Integer seed took, param_seed_takes_bigint, too: the box may hold no Integer) */
  return (seed == TY_INT || seed == TY_BIGINT) && val == TY_POLY;
}

/* The same for a box written into an ivar pinned Integer, in a program where
   a box can hold a Bignum: the checked store has no word to put it in, and
   raised "wrong argument type Integer (expected Integer)". Elsewhere the pin
   keeps the word slot, which is what the annotation is for. */
static int ivar_int_pin_box_gives_way(Compiler *c, TyKind seed, TyKind val) {
  return seed_int_box_gives_way(seed, val) && !g_promote_mode && an_named_code_makes_bigint(c);
}

/* Does ivar `name`'s pin hold against a write of `vt`? One that gives way
   is dropped, and the slot re-derives from its writes. A box gives way only
   on the settled types, as for a parameter's seed (param_seed_holds). An
   `Integer` pin written a Bignum covers it, as a parameter's seed does
   (param_seed_takes_bigint): the pin does not hold, so the write widens the
   slot to the Bignum slot as it widens one with no seed, and the pin stays,
   now on that slot. Held, the write was refused: no conversion keeps a
   Bignum in the 64-bit slot. */
int class_ivar_pin_holds(Compiler *c, ClassInfo *ci, const char *name, TyKind vt) {
  if (!class_ivar_pinned(ci, name)) return 0;
  int iv = comp_ivar_index(ci, name);
  if (iv < 0) return 1;
  if (ci->ivar_types[iv] == TY_INT && vt == TY_BIGINT) return 0;
  int form = seed_form_gives_way(ci->ivar_types[iv], vt);
  if (!form && !seed_box_gives_way(ci->ivar_types[iv], vt) &&
      !seed_boxed_values_give_way(ci->ivar_types[iv], vt) && !ivar_int_pin_box_gives_way(c, ci->ivar_types[iv], vt)) return 1;
  if (!form && !c->an.seed_box_settled) { ci->ivar_box_held = 1; return 1; }
  class_unpin_ivar(ci, name);
  ivar_set_type(ci, iv, TY_UNKNOWN);
  return 0;
}

/* The same for a parameter's seed against an argument of `at`. */
int param_seed_holds(Compiler *c, LocalVar *lv, TyKind at) {
  if (!lv->rbs_seeded) return 0;
  /* (a box handed to a container seed is the caller's object: unboxed into
     the seed's form it would be a copy the method changes in vain) */
  int form = seed_form_gives_way(lv->rbs_type, at) || seed_symkey_box_gives_way(lv->rbs_type, at);
  int box = seed_box_gives_way(lv->rbs_type, at) || seed_boxed_values_give_way(lv->rbs_type, at) ||
            (!lv->ext_abi && seed_int_box_gives_way(lv->rbs_type, at));
  if (!form && !box) return 1;
  /* (only a box the settled types still hand it: one seen mid-fixpoint may be
     a transient, and a seed it dropped never came back -- the parameter
     re-derived from the same transient and stayed boxed) */
  if (!form && !c->an.seed_box_settled) { lv->rbs_box_held = 1; return 1; }
  lv->rbs_seeded = 0;
  lv->rbs_type = TY_UNKNOWN;
  lv_set_type(lv, TY_UNKNOWN);
  return 0;
}

/* An `Integer` seed on a parameter handed a Bignum: in RBS a Bignum is an
   Integer, so the declaration covers it. The parameter takes the Bignum slot
   a parameter with no seed takes from the same call (an Integer from another
   call converts at the boundary), and the seed stays, now on that slot.
   Pinned to the 64-bit slot, the call raised a TypeError that read "wrong
   argument type Integer (expected Integer)". 1 on a change. */
int param_seed_takes_bigint(LocalVar *lv, TyKind at) {
  if (!lv->rbs_seeded || lv->rbs_type != TY_INT || at != TY_BIGINT) return 0;
  lv->rbs_type = TY_BIGINT;
  lv->nullable_int = 0;   /* (a Bignum slot holds nil as its own NULL) */
  lv_set_type(lv, TY_BIGINT);
  return 1;
}

/* And a return's against the value its body answers; a box, again, only on
   the settled types. */
int ret_seed_holds(Compiler *c, Scope *s, TyKind r) {
  if (!s->ret_rbs_seeded) return 0;
  int symkey = seed_symkey_box_gives_way(s->ret, r);
  int boxed = seed_box_gives_way(s->ret, r) || symkey;
  int form = seed_form_gives_way(s->ret, r);
  int intbox = !s->is_ext_entry && !s->is_ext_method && seed_int_box_gives_way(s->ret, r);
  if (!form && !boxed && !intbox && !seed_boxed_values_give_way(s->ret, r)) return 1;
  if (!form && !symkey && !c->an.seed_box_settled) { s->ret_rbs_box_held = 1; return 1; }
  /* The box the body answers keeps its form, which only the run time knows,
     but the seed still says what it is: a Hash, or an Array. A yielding
     method can be spliced into its caller, past the check that makes it so. */
  if (boxed && !s->yields && !s->is_proc_form)
    s->ret_rbs_cont = ty_is_hash(s->ret) || s->ret == TY_SYM_POLY_HASH ? RBS_CONT_HASH : RBS_CONT_ARRAY;
  s->ret_rbs_seeded = 0;
  s->ret_rbs_nilable = 0;
  return 0;
}

void class_pin_ivar(ClassInfo *ci, const char *name) {
  if (class_ivar_pinned(ci, name)) return;
  SP_VEC_ENSURE(ci->rbs_pin_ivars, ci->c_rbs_pin_ivars, ci->n_rbs_pin_ivars + 1, 4);
  ci->rbs_pin_ivars[ci->n_rbs_pin_ivars++] = sp_xstrdup(name);
}

/* A pinned ivar's seed was nilable: a boxed nil stored into it passes the
   seed's check (emit_rbs_checked_text_nil) */
int class_ivar_pin_nilable(ClassInfo *ci, const char *name) {
  for (int i = 0; i < ci->n_rbs_nil_ivars; i++)
    if (sp_streq(ci->rbs_nil_ivars[i], name)) return 1;
  return 0;
}
void class_pin_ivar_nilable(ClassInfo *ci, const char *name) {
  if (class_ivar_pin_nilable(ci, name)) return;
  SP_VEC_ENSURE(ci->rbs_nil_ivars, ci->c_rbs_nil_ivars, ci->n_rbs_nil_ivars + 1, 4);
  ci->rbs_nil_ivars[ci->n_rbs_nil_ivars++] = sp_xstrdup(name);
}
static void class_unpin_ivar_nilable(ClassInfo *ci, const char *name) {
  for (int i = 0; i < ci->n_rbs_nil_ivars; i++)
    if (sp_streq(ci->rbs_nil_ivars[i], name)) {
      free(ci->rbs_nil_ivars[i]);
      ci->rbs_nil_ivars[i] = ci->rbs_nil_ivars[--ci->n_rbs_nil_ivars];
      return;
    }
}

/* Record an ivar's original RBS-declared type on `ci` so --strict-rbs can
   still judge assignments and layout drops after a pin gives way. cls says
   whose variable it is: the class object's (a class-method reader's
   return) or an instance's, two variables that share the name. */
static void class_record_rbs_ivar(ClassInfo *ci, const char *name, TyKind t, TyKind parsed, int cls) {
  if (!ci || !name || t == TY_UNKNOWN) return;
  for (int i = 0; i < ci->n_rbs_orig_ivars; i++) {
    if (sp_streq(ci->rbs_orig_ivars[i], name) && !ci->rbs_orig_ivar_cls[i] == !cls) {
      ci->rbs_orig_ivar_types[i] = t;
      ci->rbs_orig_ivar_parsed[i] = parsed;
      return;
    }
  }
  if (ci->n_rbs_orig_ivars >= ci->c_rbs_orig_ivars) {
    int nc = ci->c_rbs_orig_ivars ? ci->c_rbs_orig_ivars * 2 : 4;
    ci->rbs_orig_ivars = sp_xrealloc(ci->rbs_orig_ivars, sizeof(char *) * (size_t)nc);
    ci->rbs_orig_ivar_types = sp_xrealloc(ci->rbs_orig_ivar_types, sizeof(TyKind) * (size_t)nc);
    ci->rbs_orig_ivar_cls = sp_xrealloc(ci->rbs_orig_ivar_cls, (size_t)nc);
    ci->rbs_orig_ivar_parsed = sp_xrealloc(ci->rbs_orig_ivar_parsed, sizeof(TyKind) * (size_t)nc);
    ci->c_rbs_orig_ivars = nc;
  }
  ci->rbs_orig_ivars[ci->n_rbs_orig_ivars] = sp_xstrdup(name);
  ci->rbs_orig_ivar_cls[ci->n_rbs_orig_ivars] = cls ? 1 : 0;
  ci->rbs_orig_ivar_parsed[ci->n_rbs_orig_ivars] = parsed;
  ci->rbs_orig_ivar_types[ci->n_rbs_orig_ivars++] = t;
}

/* The declared type of `name` on class cid or an ancestor. cls picks the
   class object's variable (1) or an instance's (0); a negative cls takes
   either, for a reader that has no side to give. */
static TyKind class_rbs_orig_ivar_type(const Compiler *c, int cid, const char *name, int cls, int *decl_cid) {
  for (int k = cid; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->n_rbs_orig_ivars; i++) {
      if (sp_streq(ci->rbs_orig_ivars[i], name) && (cls < 0 || !ci->rbs_orig_ivar_cls[i] == !cls)) {
        if (decl_cid) *decl_cid = k;
        return ci->rbs_orig_ivar_types[i];
      }
    }
  }
  if (decl_cid) *decl_cid = -1;
  return TY_UNKNOWN;
}
/* The declared ivar type for --strict-rbs checks: when seed_slot_type boxed a
   builtin-subclass container or String slot, returns the parsed declaration
   and sets *boxed_out to 1. */
static TyKind class_rbs_strict_ivar_type(const Compiler *c, int cid, const char *name,
                                         int cls, int *decl_cid, int *boxed_out) {
  if (boxed_out) *boxed_out = 0;
  for (int k = cid; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->n_rbs_orig_ivars; i++) {
      if (sp_streq(ci->rbs_orig_ivars[i], name) && (cls < 0 || !ci->rbs_orig_ivar_cls[i] == !cls)) {
        if (decl_cid) *decl_cid = k;
        TyKind t = ci->rbs_orig_ivar_types[i];
        TyKind p = ci->rbs_orig_ivar_parsed[i];
        if (ty_is_untyped(t) && !ty_is_untyped(p)) {
          if (boxed_out) *boxed_out = 1;
          return p;
        }
        return t;
      }
    }
  }
  if (decl_cid) *decl_cid = -1;
  return TY_UNKNOWN;
}
/* The type an --rbs seed declares for the ivar read node id names, as
   written (a Hash's a Hash, where a subclass value took the slot boxed), in
   the class of the scope the read is in (the class object's variable in a
   class method or the class body); TY_UNKNOWN when none declares it. */
TyKind rbs_ivar_read_declared(Compiler *c, int id) {
  const char *nm = nt_str(c->nt, id, "name");
  Scope *sc = comp_scope_of(c, id);
  if (!nm || !sc || sc->class_id < 0) return TY_UNKNOWN;
  int cls = sc->name ? sc->is_cmethod : 1;
  for (int k = sc->class_id; k >= 0 && k < c->nclasses; k = c->classes[k].parent) {
    const ClassInfo *ci = &c->classes[k];
    for (int i = 0; i < ci->n_rbs_orig_ivars; i++)
      if (sp_streq(ci->rbs_orig_ivars[i], nm) && !ci->rbs_orig_ivar_cls[i] == !cls) return ci->rbs_orig_ivar_parsed[i];
  }
  return TY_UNKNOWN;
}

static void seed_node_loc(const NodeTable *nt, int id, const char **file_out, int *ln_out) {
  int ln = id >= 0 ? (int)nt_int(nt, id, "node_line", 0) : 0;
  int fid = id >= 0 ? (int)nt_int(nt, id, "node_file", 0) : 0;
  const char *file = id >= 0 ? nt_file_path(nt, fid) : NULL;
  if (!file || !*file) file = nt->source_file;
  if (!file || !*file) file = "source.rb";
  *file_out = file;
  *ln_out = ln;
}

/* Does `name` belong to an override family -- defined on two related
   classes? Return declarations need family-wide agreement before they pin
   the C result; otherwise a pinned callee and a boxed dispatch caller can
   disagree (#3203). Module-function copies still use the conservative rule. */
static int method_in_override_family(Compiler *c, int class_id,
                                     const char *name, int is_cmethod) {
  if (class_id < 0 || !name) return 0;
  for (int si = an_scopes_named_first(c, name); si >= 1; si = an_scopes_named_next(c, name, si)) {
    Scope *s = &c->scopes[si];
    if (!!s->is_cmethod != !!is_cmethod) continue;
    if (!s->name || !sp_streq(s->name, name)) continue;
    if (s->class_id == class_id || s->class_id < 0) continue;
    for (int ci = s->class_id; ci >= 0; ci = c->classes[ci].parent)
      if (ci == class_id) return 1;
    for (int ci = class_id; ci >= 0; ci = c->classes[ci].parent)
      if (ci == s->class_id) return 1;
  }
  return 0;
}

/* Does every value `id` can produce name a class (a constant that is one of
   the program's classes)? The class names met are appended to `names`. */
typedef struct {
  Compiler *c;
  char *names;
  size_t cap;
  int ok;
} ClassLeaves;

/* One value position: a constant naming a class adds its name, anything
   else (a nil by absence too) fails the walk. */
static int class_leaf_check(const VpLeaf *leaf, void *ud) {
  ClassLeaves *k = ud;
  const NodeTable *nt = k->c->nt;
  if (leaf->kind == VPK_EXPR &&
      (nt_is_const_ref_kind(nt_kind(nt, leaf->node)))) {
    const char *nm = nt_str(nt, leaf->node, "name");
    if (nm && const_node_class_index(k->c, leaf->node) >= 0) {
      size_t cur = strlen(k->names), nlen = strlen(nm);
      if (!strstr(k->names, nm) && cur + nlen + 3 < k->cap) {
        if (cur) { k->names[cur++] = ','; k->names[cur++] = ' '; }
        memcpy(k->names + cur, nm, nlen + 1);
      }
      return 0;
    }
  }
  k->ok = 0;
  return 1;
}
static int value_leaves_are_classes(Compiler *c, int id, char *names, size_t cap) {
  ClassLeaves k = { c, names, cap, 1 };
  if (id < 0) return 0;
  for_each_value_position(c->nt, id, VP_AND_LEFT | VPS_ALL, class_leaf_check, &k);
  return k.ok;
}

/* A return seed naming an instance type (`-> Story`, or a union of them)
   on a method whose every value is a class (`def searched_model = Story`):
   the RBS means `singleton(Story)`. Pinned as it stands, a single class
   declared the C return as `sp_Story *` and returned the sp_Class into it,
   which the C compiler rejected without a word about the signature; a union
   compiles (both are boxed) but types every call on the value from the wrong
   side. Answers 1 when the seed must be dropped. */
static int seed_ret_contradicts_class_body(Compiler *c, Scope *s, TyKind rt, int report) {
  if (!ty_is_object(rt) && rt != TY_POLY) return 0;
  if (s->body < 0) return 0;
  char names[256] = "";
  if (!value_leaves_are_classes(c, s->body, names, sizeof names)) return 0;
  const NodeTable *nt = c->nt;
  int si = (int)(s - c->scopes);
  NT_FOREACH_KIND(nt, NK_ReturnNode, rid) {
    if (c->nscope[rid] != si || return_in_lambda(c, rid)) continue;
    int n; const int *av = nt_call_args(nt, rid, &n);
    if (!av || n != 1 || !value_leaves_are_classes(c, av[0], names, sizeof names)) return 0;
  }
  if (!report) return ty_is_object(rt);
  const char *cls = s->class_id >= 0 && s->class_id < c->nclasses ? c->classes[s->class_id].name : NULL;
  if (g_opt_strict_rbs && ty_is_object(rt)) {
    const char *file = NULL; int ln = 0;
    seed_node_loc(c->nt, s->def_node, &file, &ln);
    fprintf(stderr, "spinel: %s:%d: --strict-rbs: %s%s%s is declared to return an instance, but it returns "
                    "the class itself (%s); write singleton(...) in the signature\n",
            file, ln, cls ? cls : "", cls ? (s->is_cmethod ? "." : "#") : "", s->name ? s->name : "?", names);
    exit(1);
  }
  fprintf(stderr, "spinel: warning: --rbs: %s%s%s is declared to return an instance, but it returns "
                  "the class itself (%s); write singleton(...) in the signature. %s\n",
          cls ? cls : "", cls ? (s->is_cmethod ? "." : "#") : "", s->name ? s->name : "?", names,
          ty_is_object(rt) ? "The declaration is ignored."
                           : "Calls on its value are typed from the declaration.");
  return ty_is_object(rt);
}

static int inline_pin_agrees(Compiler *c, Scope *s, int ci, const char *ivar, const char *ret,
                             const char *params, const char *where, int from_rbs);
static int seed_reader_ivar_agrees(Compiler *c, Scope *s, const char *ivar, TyKind rt);
static void inline_pin_record(Compiler *c, Scope *s, int ci, const char *ivar, const char *ret,
                              const char *params, const char *where, const char *head);

/* A seed parameter field is `type`, applied to the next positional slot, or
   `name:type`, applied to the parameter of that name: a def orders its
   keywords as it likes, so no position can stand for one. A `::` is a
   type's path (`obj_A::Box`), not the name's colon. Splits the field;
   returns the type and leaves the name (or "") in name. */
static const char *seed_field_split(const char *field, char *name, size_t n) {
  name[0] = '\0';
  const char *colon = field ? strchr(field, ':') : NULL;
  if (!colon || colon[1] == ':') return field;
  size_t l = (size_t)(colon - field);
  if (l >= n) l = n - 1;
  memcpy(name, field, l); name[l] = '\0';
  return colon + 1;
}

static int seed_nfields(const char *list) {
  if (!list || !*list || seed_pins_nothing(list)) return 0;
  int n = 1;
  for (const char *q = list; *q; q++) n += *q == ',';
  return n;
}

/* The index of the parameter the i-th field of `list` seeds: the slot of the
   name a `name:type` field carries, or the next slot a plain field counts to
   (empty fields count too, so a skipped middle parameter shifts nothing).
   -1 past the end or for a name the scope has no parameter of. */
static int seed_field_param(const Scope *s, const char *list, int i, char *buf, size_t n) {
  if (!list || !*list || seed_pins_nothing(list)) return -1;
  int pos = 0;
  const char *p = list;
  for (int k = 0; ; k++) {
    const char *e = strchr(p, ',');
    size_t l = e ? (size_t)(e - p) : strlen(p);
    if (l >= n) l = n - 1;
    memcpy(buf, p, l); buf[l] = '\0';
    char name[128];
    const char *ty = seed_field_split(buf, name, sizeof name);
    int slot = pos;
    if (name[0]) {
      slot = -1;
      for (int j = 0; j < s->nparams; j++) if (s->pnames[j] && sp_streq(s->pnames[j], name)) { slot = j; break; }
    }
    else pos++;
    if (k == i) { memmove(buf, ty, strlen(ty) + 1); return slot; }
    if (!e) return -1;
    p = e + 1;
  }
}

/* The type `list` seeds parameter `slot` of `s` with, "" when no field does.
   The last field naming the slot wins, as it does in seed_method, which
   applies the fields in order. */
static const char *seed_type_of_param(const Scope *s, const char *list, int slot, char *buf, size_t n) {
  int nf = seed_nfields(list);
  int found = -1;
  for (int i = 0; i < nf; i++) {
    char probe[256];
    if (seed_field_param(s, list, i, probe, sizeof probe) == slot) found = i;
  }
  if (found >= 0) { seed_field_param(s, list, found, buf, n); return buf; }
  buf[0] = '\0';
  return buf;
}

/* Where a value of a program class below Hash, Array, String or Time can reach.
   A signature naming the builtin pins its slot to the builtin's layout,
   which a value of such a class cannot take without losing its class. The
   slot is boxed only where a value of the class flows into it, found by
   name over the whole program before inference: a value is a subclass
   value where a constant naming the class receives a call (`HW.new`,
   `HW.build(h)`); it stays one through the locals, instance variables and
   methods it is assigned to, passed to or returned from, and through a
   call on it or with it as an argument. Each kind has a bit. */
enum { SD_HASH = 1, SD_ARRAY = 2, SD_STRING = 4, SD_TIME = 8, SD_KINDS = 15, SD_SEEN = 16 };
typedef struct {
  char **key;
  unsigned char *val;
  int n, cap;
} SdMap;
typedef struct {
  const NodeTable *nt;
  unsigned edits;
  int count;
  SdMap vars, meths, leaves;
  unsigned char *memo;      /* by node: mask + SD_SEEN once computed in this pass */
  int changed, dyn, src, ymask, allk, mm;
  /* the kinds an untraced call can carry: into any method's parameters
     (dynp), into any instance variable (dyniv), out of a call of a name no
     def answers (dynm), and from a throw to its catch (thrown). dyn is left
     for code run from a String and a constant set by name, which can put
     any value anywhere. */
  int dynp, dyniv, dynm, thrown;
  SdMap alias_to;
  int ready, nt_cls;
  /* whether a value may be a class (sd_cls_solve): by scope (its answer), by
     instance variable, and by a def's local ("<def>:<name>"); 1 yes */
  unsigned char *cls_scope;
  int cls_nscope, cls_ready, cls_iv_any;
  SdMap cls_iv, cls_loc;
} SdTaint;
static SdTaint g_sd;

static int sd_find(const SdMap *m, const char *k) {
  for (int i = 0; i < m->n; i++) if (sp_streq(m->key[i], k)) return i;
  return -1;
}
static int sd_get(const SdMap *m, const char *k) {
  int i = k ? sd_find(m, k) : -1;
  return i < 0 ? 0 : m->val[i];
}
static void sd_or(SdMap *m, const char *k, int mask) {
  if (!k || !mask) return;
  int i = sd_find(m, k);
  if (i < 0) {
    if (m->n == m->cap) {
      m->cap = m->cap ? m->cap * 2 : 64;
      m->key = sp_xrealloc(m->key, sizeof *m->key * (size_t)m->cap);
      m->val = sp_xrealloc(m->val, (size_t)m->cap);
    }
    i = m->n++;
    m->key[i] = sp_xstrdup(k);
    m->val[i] = 0;
  }
  if ((m->val[i] | mask) != m->val[i]) { m->val[i] |= (unsigned char)mask; g_sd.changed = 1; }
}
static void sd_grow(int *field, int mask) {
  if ((*field | mask) != *field) { *field |= mask; g_sd.changed = 1; }
}
static void sd_free_map(SdMap *m) {
  for (int i = 0; i < m->n; i++) free(m->key[i]);
  free(m->key); free(m->val);
  memset(m, 0, sizeof *m);
}

/* The kinds of the builtins class k is below (its own are none), by the
   chain of reopened builtins or the builtin above the chain */
static int sd_class_kind(Compiler *c, int k) {
  if (comp_class_is_module(c, &c->classes[k]) || is_builtin_reopen(c->classes[k].name)) return 0;
  int mask = 0, bp = class_builtin_parent(c, k);
  if (bp == builtin_class_id("Hash")) mask |= SD_HASH;
  if (bp == builtin_class_id("Array")) mask |= SD_ARRAY;
  if (bp == builtin_class_id("String")) mask |= SD_STRING;
  if (comp_ary_is_time(c, k)) mask |= SD_TIME;
  int n = 0;
  for (int p = c->classes[k].parent; p >= 0 && n < 64; p = c->classes[p].parent, n++) {
    const char *pn = c->classes[p].name;
    if (!is_builtin_reopen(pn)) continue;
    if (sp_streq(pn, "Hash")) mask |= SD_HASH;
    if (sp_streq(pn, "Array")) mask |= SD_ARRAY;
    if (sp_streq(pn, "String")) mask |= SD_STRING;
  }
  return mask;
}

/* Can the value of constant write's call node `call` be a class (the case
   the taint pass reads a constant as a class below a builtin for, whatever
   its operands carry)? A reflective call can answer one (`x.class`,
   `const_get`, `Class.new(String)`, a computed send or an eval), and so can a
   method of the program whose answer may be such a call's or whose body the
   pass does not read. A literal, an operator, a conversion, a constructor of
   a program class or another builtin's call answers a value, whose kinds the
   pass reads from its receiver and arguments.

   The answers of the program's methods, instance variables and locals are
   one least fixpoint (sd_cls_solve): each starts at no and turns yes when
   one of its values may be a class by the answers so far, until none
   turns. A value reads the others' answers, never their bodies, so the
   order of the questions does not decide them, and a round costs one walk
   of the program. */
static int sd_reflective_name(const char *nm) {
  static const char *const names[] = {
    "class", "singleton_class", "superclass", "const_get", "class_variable_get", "constants", "ancestors",
    "subclasses", "attached_object", "owner", "eval", "instance_eval", "class_eval", "module_eval",
    "instance_exec", "class_exec", "module_exec", "send", "__send__", "public_send", "method", "public_method",
    "instance_method", "public_instance_method", "binding", "each_object", "instance_variable_get", NULL };
  for (int i = 0; names[i]; i++) if (sp_streq(nm, names[i])) return 1;
  return 0;
}
/* the def node around node x, -1 at the top level */
static int sd_def_of(Compiler *c, int x) {
  const int *par = comp_parent_map(c);
  for (int a = par[x]; a >= 0; a = par[a]) if (nt_kind(c->nt, a) == NK_DefNode) return a;
  return -1;
}
/* The class or module body around def node def: its node kind into *kind
   (NK_NONE for none), and whether self in def is the class side (a `def
   self.x`, a def in `class << self`) */
static const char *sd_def_owner(Compiler *c, int def, NodeKind *kind, int *class_side) {
  const NodeTable *nt = c->nt;
  const int *par = comp_parent_map(c);
  *kind = NK_NONE; *class_side = nt_ref(nt, def, "receiver") >= 0;
  for (int a = par[def]; a >= 0; a = par[a]) {
    NodeKind ak = nt_kind(nt, a);
    if (ak == NK_SingletonClassNode) *class_side = 1;
    if (ak == NK_ClassNode || ak == NK_ModuleNode) {
      *kind = ak;
      int cp = nt_ref(nt, a, "constant_path");
      return cp >= 0 ? nt_str(nt, cp, "name") : NULL;
    }
  }
  return NULL;
}
static int sd_name_is_class_like(const char *n) {
  return n && (sp_streq(n, "Class") || sp_streq(n, "Module"));
}
static int sd_name_is_root(const char *n) {
  return n && (sp_streq(n, "Object") || sp_streq(n, "BasicObject"));
}
/* May self in def node def be a class? On a class side, at the top level
   (conservatively), in a module (it may be extended into a class), and in
   an instance method of Class, Module, Object or BasicObject (a class is one
   of their instances); not in an instance method of another program class. */
static int sd_self_may_be_class(Compiler *c, int def) {
  if (def < 0) return 1;
  NodeKind k; int cs;
  const char *on = sd_def_owner(c, def, &k, &cs);
  if (cs || k == NK_NONE || k == NK_ModuleNode) return 1;
  return sd_name_is_class_like(on) || sd_name_is_root(on);
}
/* May a receiverless or self `new` in def node def make a class: where self
   may be Class or Module itself (a method of Class or Module, of a module, of
   Object or BasicObject, or at the top level)? */
static int sd_self_new_may_be_class(Compiler *c, int def) {
  if (def < 0) return 1;
  NodeKind k; int cs;
  const char *on = sd_def_owner(c, def, &k, &cs);
  if (k == NK_NONE || k == NK_ModuleNode) return 1;
  return sd_name_is_class_like(on) || (!cs && sd_name_is_root(on));
}
static int sd_cls_local(Compiler *c, int def, const char *name) {
  char kb[300];
  snprintf(kb, sizeof kb, "%d:%s", def, name ? name : "");
  return sd_get(&g_sd.cls_loc, kb) != 0;
}
static int sd_cls_ivar(const char *iv) {
  return g_sd.cls_iv_any || !iv || sd_get(&g_sd.cls_iv, iv) != 0;
}
static int sd_cls_scope(Compiler *c, int si) {
  return si < 1 || si >= g_sd.cls_nscope || !g_sd.cls_scope || g_sd.cls_scope[si];
}
static int sd_cls_val(Compiler *c, int id, int def);
/* May call node `call` (in def node def) answer a class, by the answers so far? */
static int sd_cls_call(Compiler *c, int call, int def) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, call, "name");
  if (!nm || sd_reflective_name(nm)) return 1;
  int recv = nt_ref(nt, call, "receiver");
  /* `new` makes an instance of the class it is sent to: a program class (not a module or a builtin's reopening) or
     a builtin other than Class and Module; on anything else (`Kind = Class; Kind.new(String)`, a class in a
     variable) it may make a class, and so may a receiverless one where self may be Class or Module */
  if (sp_streq(nm, "new")) {
    if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
      if (sd_self_new_may_be_class(c, def)) return 1;
    }
    else {
      if (!nt_is_const_ref_kind(nt_kind(nt, recv))) return 1;
      const char *rn = nt_str(nt, recv, "name");
      int ci = const_node_class_index(c, recv);
      int prog = ci >= 0 && ci < c->nclasses && !comp_class_is_module(c, &c->classes[ci]) && !is_builtin_reopen(c->classes[ci].name);
      int bi = !prog && rn && !sd_name_is_class_like(rn) && builtin_class_id(rn) != 0 && nt_kind(nt, recv) == NK_ConstantReadNode;
      if (!prog && !bi) return 1;
    }
  }
  for (int si = an_scopes_named_first(c, nm); si >= 1; si = an_scopes_named_next(c, nm, si))
    if (sd_cls_scope(c, si)) return 1;
  return 0;
}
/* May the value of node id, in def node def (-1: the top level), be a class, by the answers so far? */
static int sd_cls_val(Compiler *c, int id, int def) {
  const NodeTable *nt = c->nt;
  if (id < 0) return 0;
  NodeKind k = nt_kind(nt, id);
  switch (k) {
    case NK_StringNode: case NK_InterpolatedStringNode: case NK_XStringNode: case NK_InterpolatedXStringNode:
    case NK_SymbolNode: case NK_InterpolatedSymbolNode: case NK_IntegerNode: case NK_FloatNode: case NK_RationalNode:
    case NK_ImaginaryNode: case NK_NilNode: case NK_TrueNode: case NK_FalseNode: case NK_RegularExpressionNode:
    case NK_InterpolatedRegularExpressionNode: case NK_ArrayNode: case NK_HashNode: case NK_RangeNode:
    case NK_ConstantReadNode: case NK_ConstantPathNode: case NK_DefNode:
      /* (a constant read carries its own kinds: a leaf's, sd_tm_node) */
      return 0;
    case NK_SelfNode:
      return sd_self_may_be_class(c, def);
    case NK_CallNode:
      return sd_cls_call(c, id, def);
    case NK_StatementsNode: {
      int n = 0; const int *v = nt_arr(nt, id, "body", &n);
      return n ? sd_cls_val(c, v[n - 1], def) : 0;
    }
    case NK_LocalVariableReadNode:
      /* the values the def writes into the local (a parameter's are its
         callers', whose kinds sd_tm reads); at the top level, any local */
      return def < 0 || sd_cls_local(c, def, nt_str(nt, id, "name"));
    case NK_InstanceVariableReadNode:
      return sd_cls_ivar(nt_str(nt, id, "name"));
    case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
    case NK_ParenthesesNode:
      return sd_cls_val(c, nt_ref(nt, id, k == NK_ParenthesesNode ? "body" : "value"), def);
    case NK_IfNode: case NK_UnlessNode: {
      int t = nt_ref(nt, id, "statements"), e = nt_ref(nt, id, k == NK_IfNode ? "subsequent" : "else_clause");
      return sd_cls_val(c, t, def) || sd_cls_val(c, e, def);
    }
    case NK_ElseNode:
      return sd_cls_val(c, nt_ref(nt, id, "statements"), def);
    case NK_AndNode: case NK_OrNode:
      return sd_cls_val(c, nt_ref(nt, id, "left"), def) || sd_cls_val(c, nt_ref(nt, id, "right"), def);
    case NK_ReturnNode: {
      int a = nt_ref(nt, id, "arguments"), n = 0;
      const int *v = a >= 0 ? nt_arr(nt, a, "arguments", &n) : NULL;
      return n == 1 ? sd_cls_val(c, v[0], def) : 0;
    }
    default:
      return 1;
  }
}
/* (one round: turn each answer that is no to yes where one of its values may be a class; whether one turned) */
static int sd_cls_round(Compiler *c) {
  const NodeTable *nt = c->nt;
  int changed = 0;
  char kb[300];
  for (int x = 0; x < nt->count; x++) {
    NodeKind k = nt_kind(nt, x);
    const char *nm;
    switch (k) {
      case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode: {
        int def = sd_def_of(c, x);
        nm = nt_str(nt, x, "name");
        if (def < 0 || !nm || sd_cls_local(c, def, nm)) break;
        if (sd_cls_val(c, nt_ref(nt, x, "value"), def)) {
          snprintf(kb, sizeof kb, "%d:%s", def, nm);
          sd_or(&g_sd.cls_loc, kb, 1); changed = 1;
        }
        break;
      }
      case NK_InstanceVariableWriteNode: case NK_InstanceVariableOrWriteNode: case NK_InstanceVariableAndWriteNode:
        nm = nt_str(nt, x, "name");
        if (nm && !sd_cls_ivar(nm) && sd_cls_val(c, nt_ref(nt, x, "value"), sd_def_of(c, x))) { sd_or(&g_sd.cls_iv, nm, 1); changed = 1; }
        break;
      case NK_InstanceVariableOperatorWriteNode: case NK_InstanceVariableTargetNode:
        nm = nt_str(nt, x, "name");
        if (nm && !sd_cls_ivar(nm)) { sd_or(&g_sd.cls_iv, nm, 1); changed = 1; }
        break;
      case NK_CallNode: {
        nm = nt_str(nt, x, "name");
        if (!nm) break;
        int argc = 0; const int *argv = nt_call_args(nt, x, &argc);
        size_t l = strlen(nm);
        /* (the writer of a name is a write of its variable; a set by name may write any) */
        if (sp_streq(nm, "instance_variable_set") && argc >= 2) {
          if (!g_sd.cls_iv_any) { g_sd.cls_iv_any = 1; changed = 1; }
        }
        else if (l > 1 && nm[l - 1] == '=' && argc >= 1) {
          const char *iv = ivar_name_of(name_keep(nm, l - 1));
          if (!iv || sd_cls_ivar(iv)) break;
          int def = sd_def_of(c, x);
          for (int a = 0; a < argc; a++)
            if (sd_cls_val(c, argv[a], def)) { sd_or(&g_sd.cls_iv, iv, 1); changed = 1; break; }
        }
        break;
      }
      default:
        break;
    }
  }
  for (int si = 1; si < g_sd.cls_nscope; si++) {
    if (g_sd.cls_scope[si]) continue;
    const Scope *s = &c->scopes[si];
    int body = nt_ref(nt, s->def_node, "body"), r = 0;
    if (body < 0) continue;
    r = sd_cls_val(c, body, s->def_node);
    /* (and the value of each `return` in it, not in a def or a lambda inside it) */
    int cap = 64, sp = 0, *stack = sp_xmalloc(sizeof *stack * (size_t)cap);
    stack[sp++] = body;
    while (sp && !r) {
      int x = stack[--sp], ch;
      NodeKind k = nt_kind(nt, x);
      if (k == NK_DefNode || k == NK_LambdaNode) continue;
      if (k == NK_ReturnNode) { r = sd_cls_val(c, x, s->def_node); continue; }
      for (NtChildIter it = nt_children(nt, x); nt_child_next(nt, &it, &ch); ) {
        if (sp == cap) { cap *= 2; stack = sp_xrealloc(stack, sizeof *stack * (size_t)cap); }
        stack[sp++] = ch;
      }
    }
    free(stack);
    if (r) { g_sd.cls_scope[si] = 1; changed = 1; }
  }
  return changed;
}
static void sd_cls_solve(Compiler *c) {
  if (g_sd.cls_ready) return;
  g_sd.cls_ready = 1;
  g_sd.cls_nscope = c->nscopes;
  g_sd.cls_scope = sp_xcalloc((size_t)c->nscopes + 1, 1);
  /* (a method whose body the pass does not read may answer anything) */
  for (int si = 1; si < c->nscopes; si++) if (c->scopes[si].def_node < 0) g_sd.cls_scope[si] = 1;
  while (sd_cls_round(c)) { }
}
/* May the value of the constant write's call `call` be a class? */
static int sd_call_may_be_class(Compiler *c, int call) {
  sd_cls_solve(c);
  return sd_cls_call(c, call, sd_def_of(c, call));
}

static int sd_safe_name(const char *nm) {
  static const char *const safe[] = {
    "size", "length", "count", "empty?", "nil?", "is_a?", "kind_of?", "instance_of?", "==", "!=", "equal?", "eql?",
    "class", "to_s", "inspect", "hash", "frozen?", "respond_to?", "key?", "has_key?", "include?", "member?",
    "any?", "all?", "none?", "to_i", "to_f", "to_sym", "object_id", "puts", "p", "print", "format", "sprintf",
    "raise", "!", "instance_variable_get", "start_with?", "end_with?", "match?", "<=>", "===", "=~", NULL };
  for (int i = 0; safe[i]; i++) if (sp_streq(nm, safe[i])) return 1;
  return 0;
}

/* The variable `nm` as read at node id: an instance, class or global
   variable by its name, a local by its name under the def around it */
static const char *sd_var_key(Compiler *c, int id, const char *nm, char *buf, size_t cap) {
  if (!nm) return NULL;
  if (nm[0] == '@' || nm[0] == '$') return nm;
  const int *par = comp_parent_map(c);
  int d = 0;
  for (int a = id; a >= 0; a = par[a])
    if (nt_kind(c->nt, a) == NK_DefNode) { d = a + 1; break; }
  snprintf(buf, cap, "%d:%s", d, nm);
  return buf;
}
static const char *sd_param_key(const Scope *s, const char *nm, char *buf, size_t cap) {
  snprintf(buf, cap, "%d:%s", s->def_node >= 0 ? s->def_node + 1 : 0, nm);
  return buf;
}

static int sd_tm(Compiler *c, int id);
static void sd_taint_names(Compiler *c, int id, int mask) {
  const NodeTable *nt = c->nt;
  if (id < 0 || !mask) return;
  const char *nm = nt_str(nt, id, "name");
  if (nm && !nt_is_const_ref_kind(nt_kind(nt, id))) { char kb[300]; sd_or(&g_sd.vars, sd_var_key(c, id, nm, kb, sizeof kb), mask); }
  int ch;
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) sd_taint_names(c, ch, mask);
}

/* the break values of a block body, not those of a block inside it: a
   break leaves the call the block is given to, with its value */
static int sd_breaks(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int m = 0, ch;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_LambdaNode || k == NK_BlockNode) return 0;
  if (k == NK_BreakNode) return sd_tm(c, id);
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) m |= sd_breaks(c, ch);
  return m;
}

static void sd_bind_all(const Scope *s, int m) {
  char kb[300];
  for (int q = 0; q < s->nparams; q++) sd_or(&g_sd.vars, sd_param_key(s, s->pnames[q], kb, sizeof kb), m);
}
/* call argv binds the parameters of s, from argument `first` on */
static void sd_bind_args(Compiler *c, const Scope *s, const int *argv, int argc, int first, const int *am_each) {
  const NodeTable *nt = c->nt;
  /* (not by index past a rest or before posts: pnames holds the rest before them, so the position does not name the parameter) */
  int by_index = s->rest_idx < 0 && s->npost_rest == 0;
  for (int i = first; i < argc; i++) {
    int pi = i - first, m = am_each[i];
    NodeKind ak = nt_kind(nt, argv[i]);
    /* (an empty splat moves the arguments after it as much as a full one) */
    if (ak == NK_SplatNode) by_index = 0;
    if (!m) continue;
    if (ak == NK_KeywordHashNode) {
      int el, nel = 0;
      const int *els = nt_arr(nt, argv[i], "elements", &nel);
      for (el = 0; el < nel; el++) {
        int key = nt_kind(nt, els[el]) == NK_AssocNode ? nt_ref(nt, els[el], "key") : -1;
        int val = key >= 0 ? nt_ref(nt, els[el], "value") : -1;
        const char *kn = key >= 0 && nt_kind(nt, key) == NK_SymbolNode ? nt_str(nt, key, "value") : NULL;
        int q = -1;
        for (int k = 0; kn && k < s->nparams && q < 0; k++) if (sp_streq(s->pnames[k], kn)) q = k;
        /* a keyword no parameter names goes to the **rest, or as a Hash to the positional it stands at; a **splat or a computed key to any */
        if (kn && val >= 0 && q < 0 && s->kwrest_idx >= 0) q = s->kwrest_idx;
        char kb2[300];
        if (q >= 0 && val >= 0) sd_or(&g_sd.vars, sd_param_key(s, s->pnames[q], kb2, sizeof kb2), sd_tm(c, val));
        else if (kn && by_index && pi < s->nparams) sd_or(&g_sd.vars, sd_param_key(s, s->pnames[pi], kb2, sizeof kb2), m);
        else sd_bind_all(s, m);
      }
      continue;
    }
    char kb[300];
    if (ak == NK_SplatNode || ak == NK_BlockArgumentNode || !by_index) { sd_bind_all(s, m); continue; }
    if (pi < s->nparams) sd_or(&g_sd.vars, sd_param_key(s, s->pnames[pi], kb, sizeof kb), m);
  }
}
/* Could s take the positional arguments a call passes (kmin to kmax)? */
static int sd_arity_may_take(Compiler *c, const Scope *s, int kmin, int kmax) {
  const NodeTable *nt = c->nt;
  int pn = s->def_node >= 0 ? nt_ref(nt, s->def_node, "parameters") : -1;
  if (s->def_node < 0) return 1;
  if (pn < 0) return kmin == 0;
  int nreq = 0, nopt = 0, npost = 0;
  nt_arr(nt, pn, "requireds", &nreq); nt_arr(nt, pn, "optionals", &nopt); nt_arr(nt, pn, "posts", &npost);
  int kwr = nt_ref(nt, pn, "keyword_rest");
  int rest = nt_ref(nt, pn, "rest") >= 0 || (kwr >= 0 && nt_kind(nt, kwr) == NK_ForwardingParameterNode);
  return kmax >= nreq + npost && (rest || kmin <= nreq + npost + nopt);
}

static int sd_call(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  const char *nm = nt_str(nt, id, "name");
  int recv = nt_ref(nt, id, "receiver"), blk = nt_ref(nt, id, "block");
  int argc = 0;
  const int *argv = nt_call_args(nt, id, &argc);
  int mask = 0, rm = recv >= 0 ? sd_tm(c, recv) : 0, am = 0;
  int am_buf[16] = { 0 }, *am_each = argc > 16 ? sp_xcalloc((size_t)argc, sizeof *am_each) : am_buf;
  for (int i = 0; i < argc; i++) {
    am_each[i] = sd_tm(c, argv[i]);
    am |= am_each[i];
  }
  if (!nm) { if (am_each != am_buf) free(am_each); return 0; }
  /* a constant naming a class below a builtin: its calls make its values */
  if (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) {
    const char *cn = nt_str(nt, recv, "name");
    int km = sd_get(&g_sd.leaves, cn);
    if (km) { mask |= km; g_sd.src |= km; }
  }
  /* one of Time's makers on a class that is not named makes an instance of
     that class: `def self.mk = self.now` in Time runs for its subclasses too */
  else if ((g_sd.allk & SD_TIME) && (is_time_ctor_name(nm) || (sp_streq(nm, "new") && (recv < 0 || nt_kind(nt, recv) == NK_SelfNode)))) {
    mask |= SD_TIME;
    g_sd.src |= SD_TIME;
  }
  const char *callee = nm;
  int first = 0;
  int dyn_send = 0;
  int symsend = sp_streq(nm, "send") || sp_streq(nm, "__send__") || sp_streq(nm, "public_send");
  if (symsend && argc >= 1) {
    if (nt_kind(nt, argv[0]) == NK_SymbolNode && nt_str(nt, argv[0], "value")) { callee = nt_str(nt, argv[0], "value"); first = 1; }
    else {
      /* the name may be any method's, instance_variable_set and define_method among them */
      int rest_m = 0;
      for (int i = 1; i < argc; i++) rest_m |= am_each[i];
      sd_grow(&g_sd.dyniv, rest_m);
      sd_grow(&g_sd.dynm, g_sd.allk);
      /* `send(*args)`: the name and the arguments are one splat */
      if (nt_kind(nt, argv[0]) == NK_SplatNode) sd_grow(&g_sd.dynp, am);
      else dyn_send = 1;
      mask |= g_sd.allk;
    }
  }
  else if (symsend) { sd_grow(&g_sd.dynp, g_sd.src); mask |= g_sd.allk; }
  /* `req.method` with no argument is a reader, not Kernel#method */
  else if (argc >= 1 && (sp_streq(nm, "method") || sp_streq(nm, "instance_method") || sp_streq(nm, "public_method"))) {
    /* the Method is called with what its caller has: any kind the program makes */
    const char *mn = nt_kind(nt, argv[0]) == NK_SymbolNode ? nt_str(nt, argv[0], "value") : NULL;
    if (mn) {
      for (int si = an_scopes_named_first(c, mn); si >= 1; si = an_scopes_named_next(c, mn, si)) {
        char kb[300];
        for (int q = 0; q < c->scopes[si].nparams; q++) sd_or(&g_sd.vars, sd_param_key(&c->scopes[si], c->scopes[si].pnames[q], kb, sizeof kb), g_sd.src);
      }
      mask |= sd_get(&g_sd.meths, mn);
    }
    else { sd_grow(&g_sd.dynp, g_sd.src); mask |= g_sd.allk; }
  }
  /* a send by a literal name runs the builtin it names: its own arguments follow the name */
  const int *xa = argv + first, *xm = am_each + first;
  int xc = argc - first;
  /* the arguments bind the parameters of the methods of the name */
  const char *bn = sp_streq(callee, "new") ? "initialize" : callee;
  for (int si = an_scopes_named_first(c, bn); si >= 1; si = an_scopes_named_next(c, bn, si))
    sd_bind_args(c, &c->scopes[si], argv, argc, first, am_each);
  /* a send by a computed name binds those of every method that can take its arguments */
  if (dyn_send && am) {
    int kmin = 0, kmax = 0;
    for (int i = 1; i < argc; i++) {
      NodeKind ak = nt_kind(nt, argv[i]);
      if (ak == NK_SplatNode) kmax = 1 << 20;
      else if (ak == NK_KeywordHashNode) kmax++;
      else if (ak != NK_BlockArgumentNode) { kmin++; kmax++; }
    }
    for (int si = 1; si < c->nscopes; si++)
      if (c->scopes[si].name && sd_arity_may_take(c, &c->scopes[si], kmin, kmax))
        sd_bind_args(c, &c->scopes[si], argv, argc, 1, am_each);
  }
  mask |= sd_get(&g_sd.meths, callee);
  /* a name no def answers, in a program with a method_missing */
  if (g_sd.mm && !an_scopes_named_first(c, callee)) mask |= g_sd.allk;
  if (g_sd.dynm && !an_scopes_named_first(c, callee)) mask |= g_sd.dynm;
  /* a class made by Class.new(Super) has no constant to name it */
  if (sp_streq(nm, "new") && recv >= 0 && nt_kind(nt, recv) == NK_CallNode && sp_streq(nt_str(nt, recv, "name") ? nt_str(nt, recv, "name") : "", "new")) {
    int rr = nt_ref(nt, recv, "receiver");
    if (rr >= 0 && nt_is_const_ref_kind(nt_kind(nt, rr)) && nt_name_is(nt, rr, SYM_CLASS_CLS)) mask |= g_sd.allk;
  }
  /* a method defined or renamed by name */
  if (sp_streq(callee, "define_method") || sp_streq(callee, "define_singleton_method")) {
    if (xc >= 1 && nt_kind(nt, xa[0]) == NK_SymbolNode && nt_str(nt, xa[0], "value")) {
      int bm2 = blk >= 0 ? sd_tm(c, blk) : (xc >= 2 ? xm[1] : g_sd.allk);
      sd_or(&g_sd.meths, nt_str(nt, xa[0], "value"), bm2);
    }
    else {
      /* a method no def names: its callers' arguments, and its value to them */
      int bp = blk >= 0 ? nt_ref(nt, blk, "parameters") : -1;
      if (bp >= 0) sd_taint_names(c, bp, g_sd.src);
      sd_grow(&g_sd.dynm, blk >= 0 ? sd_tm(c, blk) : g_sd.allk);
    }
  }
  if (sp_streq(callee, "alias_method")) {
    if (xc == 2 && nt_kind(nt, xa[0]) == NK_SymbolNode && nt_kind(nt, xa[1]) == NK_SymbolNode &&
        nt_str(nt, xa[0], "value") && nt_str(nt, xa[1], "value")) {
      char pk[420];
      snprintf(pk, sizeof pk, "%s\x01%s", nt_str(nt, xa[0], "value"), nt_str(nt, xa[1], "value"));
      sd_or(&g_sd.alias_to, pk, 1);
    }
    else sd_grow(&g_sd.dynm, g_sd.allk);
  }
  /* code run from a String can make any value anywhere; a block run on another self reads the names the pass keys by */
  if (sp_streq(callee, "eval") || ((sp_streq(callee, "class_eval") || sp_streq(callee, "module_eval") || sp_streq(callee, "instance_eval")) && xc >= 1))
    g_sd.dyn = 1;
  if (sp_streq(callee, "const_get")) mask |= g_sd.allk;
  if (sp_streq(callee, "const_set")) g_sd.dyn = 1;
  if (sp_streq(callee, "instance_variable_get") && xc >= 1) {
    const char *iv = nt_kind(nt, xa[0]) == NK_SymbolNode ? nt_str(nt, xa[0], "value") : NULL;
    mask |= iv ? sd_get(&g_sd.vars, iv) : g_sd.allk;
  }
  if (sp_streq(callee, "instance_variable_set") && xc >= 2) {
    const char *iv = nt_kind(nt, xa[0]) == NK_SymbolNode ? nt_str(nt, xa[0], "value") : NULL;
    if (iv) sd_or(&g_sd.vars, iv, xm[1]);
    else sd_grow(&g_sd.dyniv, xm[1]);
  }
  /* an attribute reader or writer of an instance variable */
  { size_t l = strlen(callee);
    if (l > 1 && callee[l - 1] == '=') {
      if (am) sd_or(&g_sd.vars, ivar_name_of(name_keep(callee, l - 1)), am);
    }
    else if (!argc) mask |= sd_get(&g_sd.vars, ivar_name_of(callee));
  }
  /* a Struct or Data member is the argument its object is made from */
  if (sp_streq(callee, "new") || sp_streq(callee, "[]")) mask |= am;
  if (!sd_safe_name(callee)) {
    mask |= rm;
    if (!an_scopes_named_first(c, callee)) mask |= am;
  }
  /* a call that stores its argument in the receiver */
  if (am && recv >= 0 && (sp_streq(callee, "<<") || sp_streq(callee, "push") || sp_streq(callee, "unshift") ||
      sp_streq(callee, "[]=") || sp_streq(callee, "store") || sp_streq(callee, "insert") || sp_streq(callee, "append") ||
      sp_streq(callee, "prepend") || sp_streq(callee, "concat") || sp_streq(callee, "merge!") || sp_streq(callee, "update")))
    sd_taint_names(c, recv, am);
  if (blk >= 0) {
    int bm = rm | g_sd.ymask;
    int bp = nt_ref(nt, blk, "parameters");
    if (bm && bp >= 0) sd_taint_names(c, bp, bm);
    int bv = sd_tm(c, blk);
    { int bb = nt_ref(nt, blk, "body"); if (bb >= 0) mask |= sd_breaks(c, bb); }
    /* the block's value is the call's where the method is no def of the
       program with a body the pass reads, or is one that yields (then, catch, Array.new, fetch,
       sum, ...), except for the builtins whose result is not it */
    int own = 0, yd = 0;
    for (int si = an_scopes_named_first(c, callee); si >= 1; si = an_scopes_named_next(c, callee, si))
      if (c->scopes[si].def_node >= 0) { if (c->scopes[si].yields) yd = 1; else own = 1; }
    static const char *const noflow[] = {
      "each", "each_with_index", "each_pair", "each_key", "each_value", "each_char", "each_line", "each_byte",
      "times", "upto", "downto", "step", "tap", "loop", "any?", "all?", "none?", "one?", "count", "find_index",
      "index", "select", "filter", "reject", "delete_if", "keep_if", "select!", "reject!", "take_while", "drop_while",
      "define_method", "define_singleton_method", "at_exit", "lambda", "proc", NULL };
    int nf = 0;
    for (int i = 0; noflow[i] && !nf; i++) nf = sp_streq(callee, noflow[i]);
    if (yd || (!own && !nf)) mask |= bv;
  }
  /* the object an each_with_object or an inject with a start value answers */
  if (argc >= 1 && (sp_streq(callee, "each_with_object") || sp_streq(callee, "inject") || sp_streq(callee, "reduce"))) mask |= am_each[0];
  /* a thrown value reaches the catch that takes it */
  if (sp_streq(callee, "throw") && xc >= 2) sd_grow(&g_sd.thrown, xm[1]);
  if (sp_streq(callee, "catch")) mask |= g_sd.thrown;
  if (am_each != am_buf) free(am_each);
  return mask;
}

static int sd_tm_node(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  NodeKind k = nt_kind(nt, id);
  switch (k) {
    case NK_LocalVariableReadNode: case NK_InstanceVariableReadNode: case NK_GlobalVariableReadNode: case NK_ClassVariableReadNode:
    { char kb[300];
      return sd_get(&g_sd.vars, sd_var_key(c, id, nt_str(nt, id, "name"), kb, sizeof kb)) |
             (k == NK_InstanceVariableReadNode ? g_sd.dyniv : 0); }
    case NK_ConstantReadNode: case NK_ConstantPathNode: {
      /* a class below a builtin read as a value is a value of that kind
         (`klass = Sub; klass[a: 1]`), through the leaf's name */
      int km = sd_get(&g_sd.leaves, nt_str(nt, id, "name"));
      if (km) g_sd.src |= km;
      if (k == NK_ConstantPathNode) { int par = nt_ref(nt, id, "parent"); if (par >= 0) sd_tm(c, par); }
      return km;
    }
    case NK_DefNode:
      return 0;
    case NK_AliasMethodNode: {
      int nn = nt_ref(nt, id, "new_name"), on = nt_ref(nt, id, "old_name");
      const char *a = nn >= 0 ? nt_str(nt, nn, "value") : NULL, *b = on >= 0 ? nt_str(nt, on, "value") : NULL;
      if (a && b) {
        char pk[420];
        snprintf(pk, sizeof pk, "%s\x01%s", a, b);
        sd_or(&g_sd.alias_to, pk, 1);
      }
      else sd_grow(&g_sd.dynm, g_sd.allk);
      return 0;
    }
    case NK_ConstantWriteNode: case NK_ConstantPathWriteNode: {
      int v = nt_ref(nt, id, "value");
      const char *cn = nt_str(nt, id, "name");
      if (k == NK_ConstantPathWriteNode) { int tg = nt_ref(nt, id, "target"); cn = tg >= 0 ? nt_str(nt, tg, "name") : NULL; }
      int m = v >= 0 ? sd_tm(c, v) : 0;
      /* a constant whose value is a leaf class is a leaf; so is one whose
         value is a call that may answer a class the pass cannot see, other
         than a Struct or Data builder (sd_call_may_be_class: not
         `APP = App.new`, `MAX = (ENV["MAX"] || "8").to_i` or
         `NONE = "".freeze`, values whose kinds sd_tm reads) */
      if (!m && v >= 0 && nt_kind(nt, v) == NK_CallNode) {
        const char *vn = nt_str(nt, v, "name"), *rn = NULL;
        int rv = nt_ref(nt, v, "receiver");
        if (rv >= 0 && nt_is_const_ref_kind(nt_kind(nt, rv))) rn = nt_str(nt, rv, "name");
        int builder = vn && rn && ((sp_streq(rn, "Struct") && sp_streq(vn, "new")) || (sp_streq(rn, "Data") && sp_streq(vn, "define")));
        if (!builder && sd_call_may_be_class(c, v)) m = g_sd.allk;
      }
      sd_or(&g_sd.leaves, cn, m);
      return m;
    }
    case NK_CallNode:
      return sd_call(c, id);
    case NK_LocalVariableWriteNode: case NK_InstanceVariableWriteNode: case NK_GlobalVariableWriteNode: case NK_ClassVariableWriteNode:
    case NK_LocalVariableOrWriteNode: case NK_InstanceVariableOrWriteNode: case NK_GlobalVariableOrWriteNode: case NK_ClassVariableOrWriteNode:
    case NK_LocalVariableAndWriteNode: case NK_InstanceVariableAndWriteNode: case NK_GlobalVariableAndWriteNode: case NK_ClassVariableAndWriteNode:
    case NK_LocalVariableOperatorWriteNode: case NK_InstanceVariableOperatorWriteNode: case NK_GlobalVariableOperatorWriteNode: case NK_ClassVariableOperatorWriteNode: {
      int v = nt_ref(nt, id, "value");
      int m = v >= 0 ? sd_tm(c, v) : 0;
      char kb[300];
      const char *key = sd_var_key(c, id, nt_str(nt, id, "name"), kb, sizeof kb);
      sd_or(&g_sd.vars, key, m);
      return m | sd_get(&g_sd.vars, key);
    }
    case NK_MultiWriteNode: {
      int v = nt_ref(nt, id, "value");
      int m = v >= 0 ? sd_tm(c, v) : 0, ch;
      for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) if (ch != v) sd_taint_names(c, ch, m);
      return m;
    }
    case NK_YieldNode: {
      int m = 0, ch;
      for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) m |= sd_tm(c, ch);
      if (m & ~g_sd.ymask) { g_sd.ymask |= m; g_sd.changed = 1; }
      return 0;
    }
    case NK_StatementsNode: {
      int m = 0, ch;
      for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) m = sd_tm(c, ch);
      return m;
    }
    default: {
      int m = 0, ch;
      for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) m |= sd_tm(c, ch);
      return m;
    }
  }
}
static int sd_tm(Compiler *c, int id) {
  if (id < 0 || id >= g_sd.count) return 0;
  if (g_sd.memo[id] & SD_SEEN) return g_sd.memo[id] & SD_KINDS;
  g_sd.memo[id] |= SD_SEEN;   /* (a cycle reads as none) */
  int m = sd_tm_node(c, id) & SD_KINDS;
  g_sd.memo[id] = (unsigned char)(SD_SEEN | m);
  return m;
}
/* the return statements of a body, not those of a def inside it */
static int sd_returns(Compiler *c, int id) {
  const NodeTable *nt = c->nt;
  int m = 0, ch;
  NodeKind k = nt_kind(nt, id);
  if (k == NK_DefNode || k == NK_LambdaNode) return 0;
  if (k == NK_ReturnNode) return sd_tm(c, id);
  for (NtChildIter it = nt_children(nt, id); nt_child_next(nt, &it, &ch); ) m |= sd_returns(c, ch);
  return m;
}

static void sd_prepare(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (g_sd.ready && g_sd.nt == nt && g_sd.edits == (unsigned)nt->edits && g_sd.count == nt->count && g_sd.nt_cls == c->nclasses) return;
  free(g_sd.memo); free(g_sd.cls_scope);
  sd_free_map(&g_sd.vars); sd_free_map(&g_sd.meths); sd_free_map(&g_sd.leaves); sd_free_map(&g_sd.alias_to); sd_free_map(&g_sd.cls_iv); sd_free_map(&g_sd.cls_loc);
  memset(&g_sd, 0, sizeof g_sd);
  g_sd.nt = nt; g_sd.edits = (unsigned)nt->edits; g_sd.count = nt->count; g_sd.nt_cls = c->nclasses; g_sd.ready = 1;
  for (int k = 0; k < c->nclasses; k++) {
    int km = sd_class_kind(c, k);
    if (!km) continue;
    const char *rn = class_ruby_name(c, k);
    const char *lf = rn ? strrchr(rn, ':') : NULL;
    lf = lf ? lf + 1 : rn;
    sd_or(&g_sd.leaves, lf ? lf : c->classes[k].name, km);
    sd_or(&g_sd.leaves, c->classes[k].name, km);
  }
  for (int i = 0; i < g_sd.leaves.n; i++) g_sd.allk |= g_sd.leaves.val[i];
  g_sd.changed = 0;
  g_sd.memo = sp_xcalloc((size_t)nt->count + 1, 1);
  if (!g_sd.leaves.n) return;
  for (int si = 1; si < c->nscopes; si++) {
    const Scope *s = &c->scopes[si];
    if (s->name && sp_streq(s->name, "method_missing")) g_sd.mm = 1;
  }
  for (int pass = 0; pass < 24; pass++) {
    g_sd.changed = 0;
    memset(g_sd.memo, 0, (size_t)nt->count + 1);
    for (int si = 1; si < c->nscopes; si++) {
      const Scope *s = &c->scopes[si];
      if (!s->name) continue;
      /* a method whose body the pass does not see (a Struct member's
         reader, an attribute, a native one) answers a value of any kind */
      if (s->def_node < 0) { sd_or(&g_sd.meths, s->name, g_sd.allk); continue; }
      int body = nt_ref(nt, s->def_node, "body");
      if (body < 0) continue;
      sd_or(&g_sd.meths, s->name, sd_tm(c, body) | sd_returns(c, body));
    }
    for (int i = 0; i < g_sd.alias_to.n; i++) {
      /* alias_to holds "new\x01old" pairs by key, value unused: see sd_alias */
      const char *k = g_sd.alias_to.key[i], *sep = strchr(k, '\x01');
      if (!sep) continue;
      char nn[200];
      snprintf(nn, sizeof nn, "%.*s", (int)(sep - k), k);
      sd_or(&g_sd.meths, nn, sd_get(&g_sd.meths, sep + 1));
    }
    for (int id = 0; id < nt->count; id++) if (nt_kind(nt, id) == NK_ProgramNode) sd_tm(c, id);
    if (g_sd.dynp)
      for (int si = 1; si < c->nscopes; si++) {
        const Scope *s = &c->scopes[si];
        char kb[300];
        if (s->def_node >= 0) for (int q = 0; q < s->nparams; q++) sd_or(&g_sd.vars, sd_param_key(s, s->pnames[q], kb, sizeof kb), g_sd.dynp);
      }
    if (!g_sd.changed) break;
  }
}

/* The type a seeded slot takes: a Hash, Array, String or Time kind is the boxed
   value where a value of a class below that builtin can reach the slot
   (slot -2 a return, -1 an instance variable `ivar`, n >= 0 parameter n). */
static TyKind seed_slot_type(Compiler *c, TyKind t, const Scope *s, int slot, const char *ivar) {
  int bit = ty_is_hash(t) ? SD_HASH : ty_is_array(t) ? SD_ARRAY : ty_is_string(t) ? SD_STRING : t == TY_TIME ? SD_TIME : 0;
  if (!bit) return t;
  sd_prepare(c);
  if (!g_sd.leaves.n) return t;
  int hit = 0;
  if (g_sd.dyn && (g_sd.src & bit)) hit = 1;
  else if (slot == -1) hit = (sd_get(&g_sd.vars, ivar) | g_sd.dyniv) & bit;
  else if (!s || s->def_node < 0) hit = (g_sd.src & bit) != 0;
  else if (slot == -2) hit = sd_get(&g_sd.meths, s->name) & bit;
  else if (slot < s->nparams) { char kb[300]; hit = sd_get(&g_sd.vars, sd_param_key(s, s->pnames[slot], kb, sizeof kb)) & bit; }
  return hit ? TY_POLY : t;
}

/* Pin scope `s`'s return and each named parameter to its seeded type. ptypes
   is a comma-separated list: a plain field is aligned with the parameter
   index (empty fields preserved so a skipped middle param doesn't shift the
   rest), a `name:type` field with the parameter of that name. Replay also
   checks external ivar declarations, which have now all been applied. */
/* Does the other side of reader s's class (its instances for a class method, the class object for an instance method)
   use a variable of the reader's name, with no declaration of the reader's own type? The two are different variables
   laid out from the class's one type entry, so the reader's return cannot speak for the entry. */
static int seed_reader_ivar_two_sided(Compiler *c, const Scope *s, const char *ivar, TyKind rt) {
  int decl_ci, nd = 0;
  if (class_rbs_orig_ivar_type(c, s->class_id, ivar, !s->is_cmethod, &decl_ci) == rt) return 0;
  for (int p = s->class_id; p >= 0 && p < c->nclasses; p = c->classes[p].parent)
    if ((s->is_cmethod ? comp_inst_ivar_index(&c->classes[p], ivar) : comp_class_ivar_index(&c->classes[p], ivar)) >= 0) return 1;
  const int *ds = comp_descendants(c, s->class_id, &nd);
  for (int q = 0; q < nd; q++)
    if ((s->is_cmethod ? comp_inst_ivar_index(&c->classes[ds[q]], ivar) : comp_class_ivar_index(&c->classes[ds[q]], ivar)) >= 0) return 1;
  return 0;
}
static void seed_method(Compiler *c, Scope *s, const char *ret_tok, char *ptypes,
                         const char *where, const char *head, int from_rbs, int replay) {
  if (!s) return;
  if (ret_tok && sp_streq(ret_tok, "-void")) s->ret_rbs_void = 1;
  int ret_nilable = 0, ret_unpinned = 0;
  TyKind rt0 = parse_seed_type(c, ret_tok, &ret_nilable, &ret_unpinned);
  if (ret_unpinned == SEED_UNPINNED_TABLE) s->ret_rbs_parsed_type = TY_POLY_ARRAY;
  TyKind rt = seed_slot_type(c, rt0, s, -2, NULL);
  if (rt != TY_UNKNOWN && seed_ret_contradicts_class_body(c, s, rt, 1)) rt = TY_UNKNOWN;
  if (rt != TY_UNKNOWN) {
    scope_set_ret(s, rt); s->ret_rbs_seeded = 1; s->ret_rbs_type = rt;
    s->ret_rbs_parsed_type = rt0;
    s->ret_rbs_type_nilable = ret_nilable != 0;
    /* `String?` is as nilable as `Integer?`: a bare `const char *` slot
       carries nil as NULL, so the seed has to record it or the implicit
       nil arm returns the empty string instead (#4250). */
    s->ret_rbs_nilable = ret_nilable &&
                         (rt == TY_INT || rt == TY_FLOAT || rt == TY_STRING);
    s->ret_rbs_cont_nil = ret_nilable && (ty_is_hash(rt) || ty_is_array(rt));
    /* A memoized CONTAINER reader (`def self.table; @table ||= {}; end`) IS
       its ivar: pinning only the return left the slot poly, and the seeded
       narrowing then cast a PolyPolyHash payload to the declared hash -- a
       segfault on the first read (#3779). Pin the ivar the body answers too.
       Containers only: a scalar slot pinned this way loses the nil a boxed
       reader legitimately answers. */
    if ((ty_is_hash(rt) || ty_is_array(rt)) && !ret_nilable &&
        s->class_id >= 0 && s->class_id < c->nclasses && s->body >= 0) {
      const NodeTable *nt = c->nt;
      int bn = 0; const int *bb = nt_arr(nt, s->body, "body", &bn);
      if (bb && bn > 0) {
        int last = bb[bn - 1];
        NodeKind lk = nt_kind(nt, last);
        if (lk == NK_InstanceVariableOrWriteNode || lk == NK_InstanceVariableReadNode) {
          const char *ivn = nt_str(nt, last, "name");
          if (ivn && ivn[0] == '@' && seed_reader_ivar_two_sided(c, s, ivn, rt)) {
            /* (nor is the return pinned: a container read out of an entry both sides type has the form the entry gives it) */
            scope_set_ret(s, TY_UNKNOWN);
            s->ret_rbs_seeded = 0; s->ret_rbs_type = TY_UNKNOWN; s->ret_rbs_parsed_type = TY_UNKNOWN;
            s->ret_rbs_type_nilable = 0; s->ret_rbs_cont_nil = 0;
          }
          else if (ivn && ivn[0] == '@') {
            /* The return also declares this ivar's representation: check it
               before replacing a pin and retain an inline origin for later
               ivar declarations, other readers and contradiction checks. */
            /* (a class-method reader's ivar is the class object's, and an
               instance's of the name is another variable of the same type
               entry: only a declaration of this very type is held beside
               it, seed_reader_ivar_two_sided) */
            if (!inline_pin_agrees(c, NULL, s->class_id, ivn, ret_tok, NULL, where, from_rbs)) return;
            if (replay && !seed_reader_ivar_agrees(c, s, ivn, rt)) return;
            ClassInfo *ci = &c->classes[s->class_id];
            int idx = comp_ivar_intern(ci, ivn, s->is_cmethod ? IVS_CLASS : IVS_INST);
            ivar_set_type(ci, idx, rt);
            class_pin_ivar(ci, ivn);
            if (ret_nilable) class_pin_ivar_nilable(ci, ivn);
            class_record_rbs_ivar(ci, ivn, rt, rt0, s->is_cmethod);
            if (!from_rbs) {
              inline_pin_record(c, NULL, s->class_id, ivn, ret_tok, NULL, where, head);
            }
          }
        }
      }
    }
  }
  if (!ptypes) return;
  char field[256];
  int nf = seed_nfields(ptypes);
  for (int i = 0; i < nf; i++) {
    int slot = seed_field_param(s, ptypes, i, field, sizeof field);
    if (slot < 0 || slot >= s->nparams) continue;   /* a name the def has not */
    /* A rest or keyword rest slot is typed by construction (the poly array
       or hash its callers' arguments are gathered into), and the extractor
       gives it an empty field. A field that still lands on one comes from a
       signature that declares an optional positional where the def gathers
       its arguments (`?Integer c` for `def m(*c)`): pinning the gathered
       array to the element's type would make every call pass an Array to a
       slot of another C type. */
    if (slot == s->rest_idx || slot == s->kwrest_idx) continue;
    /* A default the body runs itself leaves a private Symbol as the omitted
       argument (desugar_param_default_assigns_local_at), which the declared
       type does not hold: pinned, the default never ran. */
    if (s->pdefault && pdl_is_absent_marker(c->nt, s->pdefault[slot])) continue;
    int param_nilable = 0, param_unpinned = 0;
    TyKind pt0 = parse_seed_type(c, field, &param_nilable, &param_unpinned);
    if (param_unpinned == SEED_UNPINNED_TABLE) {
      LocalVar *lv = scope_local(s, s->pnames[slot]);
      if (lv) lv->rbs_parsed_type = TY_POLY_ARRAY;
      continue;
    }
    TyKind pt = seed_slot_type(c, pt0, s, slot, NULL);
    int box_kind = pt == TY_POLY && pt0 != TY_POLY ? (ty_is_array(pt0) ? 1 : ty_is_string(pt0) ? 3 : 0) : 0;
    /* `nil` types a parameter that only ever holds nil. No C slot kind
       carries just nil (codegen refuses a TY_NIL parameter), so the slot
       binds boxed, as an_phase_late_widen makes a nil-only local: every
       caller hands it a boxed nil, and nil_only tells the reads so. */
    int nil_param = pt == TY_NIL;
    if (nil_param) pt = TY_POLY;
    if (pt != TY_UNKNOWN) {
      LocalVar *lv = scope_local(s, s->pnames[slot]);
      if (lv) {
        if (box_kind) lv->rbs_box = box_kind;
        lv_set_type(lv, pt); lv->rbs_seeded = 1; lv->rbs_type = pt; lv->rbs_decl_type = pt;
        lv->rbs_parsed_type = pt0;
        lv->rbs_nilable = (unsigned char)(param_nilable != 0);
        if (nil_param) lv->nil_only = 1;
        /* a nilable int parameter can hold nil like any other: mark it so
           it is an oint and boxing it answers nil rather than a number */
        if (param_nilable && (ty_is_int_or_float(pt))) lv->nullable_int = 1;
      }
    }
    /* `Array[Point]`: a boxed array the narrowing may make one of Point
       (lv->oa_seed). Not pinned, or the pass would skip the slot; a host
       calling an --ext-entry gets the sp_PtrArray its uses allow. */
    else if (!param_nilable) {
      int oc = seed_obj_array_class(c, field);
      LocalVar *lv = oc >= 0 ? scope_local(s, s->pnames[slot]) : NULL;
      if (lv) {
        if (ty_is_untyped(lv->type)) lv_set_type(lv, TY_POLY_ARRAY);
        lv->oa_seed = oc + 1;
      }
    }
  }
}

/* Returns in an override family must be decided after both inline and
   external declarations have arrived. Parameters can be applied immediately.
   Allocate only when an RBS declaration actually names an overridden method. */
static int seed_tok_unpinned(Compiler *c, const char *tok);

static void seed_declared_method(Compiler *c, Scope *s, const char *ret, char *params,
                                 const char *where, const char *head, int from_rbs) {
  if (!s) return;
  if (!method_in_override_family(c, s->class_id, s->name, s->is_cmethod)) {
    seed_method(c, s, ret, params, where, head, from_rbs, 0);
    return;
  }
  seed_method(c, s, NULL, params, where, head, from_rbs, 0);
  if (!ret || !*ret || seed_pins_nothing(ret)) return;
  struct RbsState *rs = rbs_state(c);
  if (!rs->family_returns) {
    rs->family_returns = sp_xcalloc((size_t)c->nscopes, sizeof(*rs->family_returns));
    rs->family_returns_n = c->nscopes;
  }
  SeedFamilyReturn *p = &rs->family_returns[s->idx];
  /* (every declaration that reaches the definition counts, whichever is
     read first: the family is left to inference only if none pins) */
  if (!seed_tok_unpinned(c, ret)) p->pinned_seen = 1;
  if (p->ret) return;  /* duplicate declarations have already been checked */
  p->ret = sp_xstrdup(ret);
  p->where = strdup(where ? where : "");
  p->head = head ? sp_xstrdup(head) : NULL;
  p->from_rbs = from_rbs;
}

/* The oldest defining ancestor anchors the whole family, including siblings.
   Walk the class chain directly: reachability has not been computed yet. */
static int seed_family_root(Compiler *c, const Scope *s) {
  int root = s->class_id;
  for (int si = an_scopes_named_first(c, s->name); si >= 1; si = an_scopes_named_next(c, s->name, si)) {
    const Scope *other = &c->scopes[si];
    if (!!other->is_cmethod != !!s->is_cmethod || other->class_id < 0) continue;
    for (int ci = root; ci >= 0; ci = c->classes[ci].parent)
      if (ci == other->class_id) { root = ci; break; }
  }
  return root;
}

/* An objunion_ token as master read it: poly (with its '?'). */
static TyKind parse_seed_type_union_poly(Compiler *c, const char *tok, int *nilable_out) {
  int sv = g_union_as_poly;
  g_union_as_poly = 1;
  TyKind t = parse_seed_type(c, tok, nilable_out, NULL);
  g_union_as_poly = sv;
  return t;
}
/* Does tok leave its slot to inference (a union of classes under one base)? */
static int seed_tok_unpinned(Compiler *c, const char *tok) {
  int unpinned = 0;
  return parse_seed_type(c, tok, NULL, &unpinned) == TY_UNKNOWN && unpinned;
}

/* 0: the family's returns disagree. 1: they agree, and every one is a union
   of classes the seed leaves to inference. 2: they agree, a union of classes
   among them read as poly, as it was before such a union could be left to
   inference: a family that mixes one with another type keeps that pin. */
static int seed_family_return_agrees(Compiler *c, const Scope *s) {
  const SeedFamilyReturn *p = &c->rbs->family_returns[s->idx];
  int nilable = 0;
  TyKind want = parse_seed_type_union_poly(c, p->ret, &nilable);
  if (want == TY_UNKNOWN || s->is_include_copy) return 0;
  int all_unpinned = !p->pinned_seen;
  int root = seed_family_root(c, s);
  for (int si = an_scopes_named_first(c, s->name); si >= 1; si = an_scopes_named_next(c, s->name, si)) {
    Scope *other = &c->scopes[si];
    if (!!other->is_cmethod != !!s->is_cmethod || other->class_id < 0) continue;
    int ci = other->class_id;
    while (ci >= 0 && ci != root) ci = c->classes[ci].parent;
    if (ci < 0) continue;
    const SeedFamilyReturn *q = &c->rbs->family_returns[si];
    /* Copies keep their existing conservative behavior. A replaced or
       unannotated definition cannot supply agreement for a live override. */
    if (other->is_include_copy || other->replaced || !q->ret) return 0;
    int got_nilable = 0;
    TyKind got = parse_seed_type_union_poly(c, q->ret, &got_nilable);
    if (got != want || got_nilable != nilable) return 0;
    /* A seed this body cannot take must not authorize the rest of the family. */
    if (seed_ret_contradicts_class_body(c, other, got, 0)) return 0;
    if (q->pinned_seen) all_unpinned = 0;
  }
  return all_unpinned ? 1 : 2;
}

static void inline_warn(const char *where, const char *fmt, const char *a, const char *b);

void apply_seed_family_returns(Compiler *c) {
  if (!c->rbs || !c->rbs->family_returns) return;
  struct RbsState *rs = c->rbs;
  int was_frozen = comp_scope_index_is_frozen();
  comp_scope_index_set_frozen(1);
  for (int si = 1; si < c->nscopes; si++) {
    SeedFamilyReturn *p = &rs->family_returns[si];
    if (!p->ret) continue;
    Scope *s = &c->scopes[si];
    int agrees = seed_family_return_agrees(c, s);
    if (agrees) {
      int sv = g_union_as_poly;
      g_union_as_poly = agrees == 2;
      seed_method(c, s, p->ret, NULL, p->where, p->head, p->from_rbs, 1);
      g_union_as_poly = sv;
    }
    else if (p->head)
      inline_warn(p->head, "the return type of %s is not applied: the method is overridden in a related class, "
                           "and not every definition declares the same return representation (its parameter types are applied)%s",
                  s->name, "");
    else
      fprintf(stderr, "warning: --rbs: %s%s%s: the return type is not applied: the method is overridden in a related class, "
                      "and not every definition declares the same return representation (its parameter types are applied)\n",
              c->classes[s->class_id].name, s->is_cmethod ? "." : "#", s->name);
  }
  for (int si = 1; si < rs->family_returns_n; si++) {
    free(rs->family_returns[si].ret);
    free(rs->family_returns[si].where);
    free(rs->family_returns[si].head);
  }
  free(rs->family_returns);
  rs->family_returns = NULL;
  rs->family_returns_n = 0;
  comp_scope_index_set_frozen(was_frozen);
}

/* A method the seed file declares twice with different signatures (two .rbs
   of one directory, one per route helper, both naming `H.path`): the later
   record would replace the earlier one, so a call the first one contradicts
   builds. Said once, naming the method and both signatures. */
typedef struct { char *key; char *sig; } SeedDecl;
/* Each objunion_ token of a signature as master wrote it, poly (with its
   '?'), so two declarations agree where they did then. In place: poly is
   shorter than the token. */
static void seed_sig_union_poly(char *sig) {
  char *w = sig;
  for (const char *r = sig; *r; ) {
    if (*r == ' ' || *r == ',') { *w++ = *r++; continue; }
    /* one field: a keyword one is name:type, split where seed_field_split
       splits it (the first ':', unless it begins a "::") */
    const char *e = r;
    while (*e && *e != ' ' && *e != ',') e++;
    const char *ty = r;
    const char *colon = memchr(r, ':', (size_t)(e - r));
    if (colon && colon[1] != ':') ty = colon + 1;
    while (r < ty) *w++ = *r++;
    if (!strncmp(ty, "objunion_", 9) && e - ty >= 9) {
      int nil = e[-1] == '?';
      memcpy(w, "poly", 4); w += 4;
      if (nil) *w++ = '?';
      r = e;
    }
    else while (r < e) *w++ = *r++;
  }
  *w = '\0';
}
static void seed_decl_note(SeedDecl **tab, int *n, int *cap, ANameHash *index, const char *kind,
                           const char *cls, const char *name, const char *ret, const char *params) {
  /* (whole names too: a key cut short could make two methods one) */
  const char *kc = cls ? cls : "Object";
  size_t kl = strlen(kind) + 1 + strlen(kc) + 1 + strlen(name) + 1;
  char *key = (char *)sp_xmalloc(kl);
  snprintf(key, kl, "%s %s %s", kind, kc, name);
  /* (the whole text, each union of classes rewritten as master wrote it: a
     seed line has no length limit, so two signatures may differ anywhere) */
  char *rr = sp_xstrdup(ret ? ret : ""), *rp = sp_xstrdup(params ? params : "");
  seed_sig_union_poly(rr); seed_sig_union_poly(rp);
  size_t sl = strlen(rr) + 1 + strlen(rp) + 1;
  char *sig = (char *)sp_xmalloc(sl);
  snprintf(sig, sl, "%s %s", rr, rp);
  free(rr); free(rp);
  int i = anh_find(index, key);
  if (i >= 0) {
    if (strcmp((*tab)[i].sig, sig) != 0) {
      fprintf(stderr, "spinel: --rbs declares %s%s%s twice with different signatures:\n"
                      "  (%s) and (%s)\n"
                      "  A seed is trusted and the later one would replace the earlier: keep one declaration, "
                      "or give the methods different names.\n",
              cls ? cls : "", cls ? (strcmp(kind, "cmeth") == 0 ? "." : "#") : "", name,
              (*tab)[i].sig, sig);
      exit(1);
    }
    free(sig);
    free(key);
    return;
  }
  if (*n == *cap) { *cap = *cap ? *cap * 2 : 16; *tab = (SeedDecl *)sp_xrealloc(*tab, sizeof(SeedDecl) * (size_t)*cap); }
  (*tab)[*n].key = key; (*tab)[*n].sig = sig;
  anh_add(index, (*tab)[*n].key); (*n)++;
}

/* An ivar the seed declares with untyped elements (`Array[untyped]`, or
   `Hash[untyped, untyped]` and `untyped`, which seed the box) may come to
   hold any element, and nothing follows a store through the pinned slot
   back to the literal it holds: a literal written into it, its own and its
   subclasses' writes, is built with boxed elements, as a literal is built
   whose local is given an element of another kind. Typed by its elements,
   `@list = [1.5]` was refused as an Array[Float] in an Array[untyped] slot,
   and `@c = {"a" => 1}` boxed whole raised on a store of a Symbol key. */
static void seed_ivar_literals_untyped(Compiler *c, int cur_ci, const char *ivn, TyKind t) {
  if (t != TY_POLY_ARRAY && t != TY_POLY && t != TY_POLY_POLY_HASH) return;
  if (!c->arr_want || !c->hash_want) return;
  const NodeTable *nt = c->nt;
  for (int k = 0; k < 2; k++) {
    NT_FOREACH_KIND(nt, k ? NK_InstanceVariableOrWriteNode : NK_InstanceVariableWriteNode, wid) {
      const char *wn = nt_str(nt, wid, "name");
      if (!wn || !sp_streq(wn, ivn)) continue;
      Scope *wsc = comp_scope_of(c, wid);
      if (!wsc || wsc->is_cmethod || wsc->class_id < 0 ||
          (wsc->class_id != cur_ci && !is_descendant(c, wsc->class_id, cur_ci))) continue;
      int wv = nt_paren_single(nt, nt_ref(nt, wid, "value"));
      if (wv < 0 || wv >= c->node_cap) continue;
      NodeKind vk = nt_kind(nt, wv);
      if (vk == NK_ArrayNode && t != TY_POLY_POLY_HASH && c->arr_want[wv] == TY_UNKNOWN)
        comp_set_arr_want(c, wv, TY_POLY_ARRAY);
      else if (vk == NK_HashNode && t != TY_POLY_ARRAY && c->hash_want[wv] == TY_UNKNOWN)
        comp_set_hash_want(c, wv, TY_POLY_POLY_HASH);
    }
  }
}

/* Pin instance variable `a1` of class `cur_ci` to seed type `a2`, as an
   `ivar` seed line does (an Array[Foo] or nested table type is a request for
   narrow_object_arrays rather than a pin). */
static void seed_class_ivar(Compiler *c, int cur_ci, const char *a1, const char *a2) {
  int oac = seed_obj_array_class(c, a2);
  int nreq = oac >= 0 ? 0 : seed_nested_array_req(a2);
  char ivq[300];
  snprintf(ivq, sizeof ivq, "%s%s", a1[0] == '@' ? "" : "@", a1);
  int t_nilable = 0;
  TyKind t0 = (oac >= 0 || nreq) ? TY_UNKNOWN : parse_seed_type(c, a2, &t_nilable, NULL);
  TyKind t = t0 == TY_UNKNOWN ? TY_UNKNOWN : seed_slot_type(c, t0, NULL, -1, ivq);
  if (oac >= 0 || nreq) {   /* a request for narrow_object_arrays, not a pin */
    char ivn[300];
    snprintf(ivn, sizeof ivn, "%s%s", a1[0] == '@' ? "" : "@", a1);
    int idx = comp_ivar_intern(&c->classes[cur_ci], ivn, IVS_INST);
    c->classes[cur_ci].ivar_oa_seed[idx] = nreq ? nreq : oac + 1;
    if (nreq) class_record_rbs_ivar(&c->classes[cur_ci], ivn, TY_POLY, TY_POLY_ARRAY, 0);
    /* `@t = []` under a nested seed: the empty literal's default kind is
       the int array, which would type the ivar as one and keep it out of
       the narrowing pass altogether. The seed says the literal is the
       table, so it starts as the poly array the pass narrows (#4484). */
    if (nreq && c->arr_want) {
      const NodeTable *nt = c->nt;
      NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, wid) {
        const char *wn = nt_str(nt, wid, "name");
        int wv = nt_ref(nt, wid, "value");
        if (!wn || !sp_streq(wn, ivn) || !is_empty_array_literal(nt, wv, c->node_cap)) continue;
        Scope *wsc = comp_scope_of(c, wid);
        if (!wsc || wsc->class_id != cur_ci) continue;
        if (c->arr_want[wv] == TY_UNKNOWN) comp_set_arr_want(c, wv, TY_POLY_ARRAY);
      }
    }
  }
  else if (t != TY_UNKNOWN) {
    ClassInfo *ci = &c->classes[cur_ci];
    /* The extractor emits the name WITHOUT the sigil (`ivar w1 obj_Mat`),
       but ClassInfo interns parse-time ivars as `@w1`. Interning the bare
       token created a PHANTOM parallel ivar: the seed typed and pinned
       "w1" while every lookup asked about "@w1" -- so seeds never pinned
       the real ivar, and the phantom's static emission strips the first
       character (`ivars[j] + 1` assumes the sigil), colliding `w1`/`b1`
       into two `civ_..._1` statics of conflicting C types (the toy FFN
       double-emission). Normalize to the sigil form. */
    char ivn[300];
    snprintf(ivn, sizeof ivn, "%s%s", a1[0] == '@' ? "" : "@", a1);
    int idx = comp_ivar_intern(ci, ivn, IVS_INST);
    ivar_set_type(ci, idx, t);
    class_pin_ivar(ci, ivn);
    /* (a seed of the class's own that is not nilable refuses nil, where
       the parent's nilable one was copied in first: `@io: IO` under a
       parent's `@io: IO?`, an IO staying a typed slot either way) */
    if (t_nilable) class_pin_ivar_nilable(ci, ivn);
    else class_unpin_ivar_nilable(ci, ivn);
    class_record_rbs_ivar(ci, ivn, t, t0, 0);
    seed_ivar_literals_untyped(c, cur_ci, ivn, t);
  }
}

/* The signature seeded on module function ms goes with the copies the
   include pass made of it (include_module_methods): the signature belongs
   to the def, and an includer's receiverless call runs its copy. A copy in
   a class whose override family shares the return takes the parameter
   types only, as the def itself does. */
static void seed_module_function_copies(Compiler *c, const Scope *ms, const char *ret, const char *params,
                                        const char *where, const char *head, int from_rbs) {
  if (!ms || !ms->is_module_function) return;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s == ms || !s->is_include_copy || s->def_node != ms->def_node) continue;
    char *pcopy = params ? sp_xstrdup(params) : NULL;
    seed_method(c, s, method_in_override_family(c, s->class_id, comp_scope_user_name(s), 0) ? NULL : ret,
                pcopy, where, head, from_rbs, 0);
    free(pcopy);
    /* an annotation on the def is one on each copy: a later --rbs
       signature for the includer's method meets it (inline_pin_agrees) */
    if (!from_rbs) inline_pin_record(c, s, -1, NULL, ret, params, where, head);
  }
}

/* The instance variable a reader's body is (`def items = @items`, or the
   memoized `@items ||= ...`), or NULL. */
static const char *scope_reader_ivar(const Compiler *c, const Scope *s) {
  const NodeTable *nt = c->nt;
  if (s->body < 0) return NULL;
  int bn = 0; const int *bb = nt_arr(nt, s->body, "body", &bn);
  if (!bb || bn <= 0) return NULL;
  NodeKind lk = nt_kind(nt, bb[bn - 1]);
  if (lk != NK_InstanceVariableOrWriteNode && lk != NK_InstanceVariableReadNode) return NULL;
  const char *ivn = nt_str(nt, bb[bn - 1], "name");
  return ivn && ivn[0] == '@' ? ivn : NULL;
}

static const char *mixin_sig_ret(Compiler *c, const Scope *o);
static int inline_tok_same(const char *a, const char *b);
static int scope_is_mixin_copy(const Scope *s) {
  return s && (s->is_include_copy || s->is_extend_copy || s->is_prepend_copy || s->origin_module_ci);
}
/* Does the copy s of a module's reader, with return `ret`, stand beside a
   copy of another module's reader of the same variable name on the class's
   other side (one from `extend`, one from `include`) whose signature has
   another return type? The class object's variable and an instance's are
   two variables that the class lays out from one type, so neither copy
   takes its signature: the pair runs as it does with no signature. */
static int mixin_reader_sides_clash(Compiler *c, const Scope *s, const char *ret) {
  int nilable = 0;
  TyKind rt = ret ? parse_seed_type(c, ret, &nilable, NULL) : TY_UNKNOWN;
  if (!(ty_is_hash(rt) || ty_is_array(rt)) || nilable || s->class_id < 0) return 0;
  const char *iv = scope_reader_ivar(c, s);
  if (!iv) return 0;
  for (int si = 1; si < c->nscopes; si++) {
    const Scope *o = &c->scopes[si];
    if (o == s || o->class_id != s->class_id || !o->is_cmethod == !s->is_cmethod || o->def_node == s->def_node) continue;
    if (!scope_is_mixin_copy(o)) continue;
    const char *oiv = scope_reader_ivar(c, o);
    if (!oiv || !sp_streq(oiv, iv)) continue;
    const char *oret = mixin_sig_ret(c, o);
    int on = 0;
    TyKind ot = oret ? parse_seed_type(c, oret, &on, NULL) : TY_UNKNOWN;
    if ((ty_is_hash(ot) || ty_is_array(ot)) && !on && !inline_tok_same(ret, oret)) return 1;
  }
  return 0;
}

/* The signature of a mixed-in module's method ms goes with the copies made
   of it for each class the module is mixed into (include, extend, prepend):
   a call on an includer runs its copy, a Scope of its own that shares the
   def node. A copy in a class whose override family shares the return takes
   the parameter types only. */
static void seed_mixin_copies(Compiler *c, const Scope *ms, const char *ret, const char *params,
                              const char *where, const char *head, int from_rbs) {
  if (!ms || ms->is_module_function || ms->def_node < 0) return;
  /* a signature for one class's copy (`class A` with `def id: ...` in a
     --rbs file, A including the module) is that copy's alone */
  if (ms->is_include_copy || ms->is_extend_copy || ms->is_prepend_copy || ms->origin_module_ci) return;
  for (int si = 1; si < c->nscopes; si++) {
    Scope *s = &c->scopes[si];
    if (s == ms || s->def_node != ms->def_node || s->class_id == ms->class_id) continue;
    if (!s->is_include_copy && !s->is_extend_copy && !s->is_prepend_copy && !s->origin_module_ci) continue;
    /* (the class's own --rbs signature stays, read ahead of the module's or after it) */
    if (from_rbs && s->rbs_own_sig) continue;
    if (mixin_reader_sides_clash(c, s, ret)) {
      fprintf(stderr, "spinel: %s: warning: %sthe signature of `%s` is not applied to its copy in %s: a reader of %s "
                      "mixed in on the class's other side has another return type, and a class has one type for "
                      "the class object's variable and an instance's\n",
              head && head[0] ? head : where && where[0] ? where : "(a .rbs file)", from_rbs ? "" : "inline RBS: ",
              comp_scope_user_name(s), c->classes[s->class_id].name, scope_reader_ivar(c, s));
      continue;
    }
    /* (a reader's return is checked against the copy's class's own ivar
       declaration before it pins the ivar: seed_method's replay) */
    char *pcopy = params ? sp_xstrdup(params) : NULL;
    seed_method(c, s, method_in_override_family(c, s->class_id, comp_scope_user_name(s), s->is_cmethod) ? NULL : ret,
                pcopy, where, head, from_rbs, 1);
    free(pcopy);
    if (!from_rbs) inline_pin_record(c, s, -1, NULL, ret, params, where, head);
  }
}

/* ---- inline RBS (docs/inline-rbs.md) ----
   The parser attaches each applied annotation to its node as attributes
   (rbs_ret / rbs_params on a def, rbs_ivar on an attr_* call,
   rbs_ivars on a class or module node; rbs_line / rbs_col / rbs_file name the
   comment, and rbs_names spells each tag the way the comment wrote it).
   apply_inline_rbs pins them through the same helpers as the seed file, so
   the slots and flags are the ones the equivalent --rbs signature gives; the
   method is found by its def node and the class by the node's class body,
   so no class name is matched. It runs just before apply_rbs_seeds, which
   then checks each .rbs signature against what an annotation pinned. */


static void inline_pin_record(Compiler *c, Scope *s, int ci, const char *ivar, const char *ret,
                              const char *params, const char *where, const char *head) {
  struct RbsState *rs = rbs_state(c);
  rs->inline_pins = sp_xrealloc(rs->inline_pins, sizeof(InlinePin) * (size_t)(rs->n_inline_pins + 1));
  InlinePin *p = &rs->inline_pins[rs->n_inline_pins++];
  p->s = s; p->ci = ci;
  p->def_node = s ? s->def_node : -1;
  p->ivar = ivar ? sp_xstrdup(ivar) : NULL;
  p->ret = ret ? sp_xstrdup(ret) : NULL;
  p->params = params ? sp_xstrdup(params) : NULL;
  snprintf(p->where, sizeof p->where, "%s", where);
  snprintf(p->head, sizeof p->head, "%s", head);
}

static int inline_seed_tok_ok(Compiler *c, const char *tok) {
  if (!tok || !*tok || seed_pins_nothing(tok)) return 1;
  int unpinned = 0;
  return parse_seed_type(c, tok, NULL, &unpinned) != TY_UNKNOWN || unpinned;
}

/* Do two seed tokens say the same type? Both sides are mapped by rbs_map.c,
   so one type is one token (`T | nil` is `T?`) and agreement is equality of
   the tokens -- not of the TyKind they parse to, which is the same for every
   array of objects. Unsaid on either side agrees. */
static const char *inline_tok_union_poly(const char *t) {
  if (strncmp(t, "objunion_", 9) != 0) return t;
  size_t n = strlen(t);
  return n && t[n - 1] == '?' ? "poly?" : "poly";
}
static int inline_tok_same(const char *a, const char *b) {
  if (!a || !*a || seed_pins_nothing(a) || !b || !*b || seed_pins_nothing(b)) return 1;
  /* a union of classes agrees where it did when every one was poly */
  return sp_streq(inline_tok_union_poly(a), inline_tok_union_poly(b));
}

/* the i-th comma field of a parameter list into buf ("" past the end) */
static const char *inline_field(const char *list, int i, char *buf, size_t n) {
  buf[0] = '\0';
  if (!list) return buf;
  const char *p = list;
  for (int k = 0; k < i; k++) { p = strchr(p, ','); if (!p) return buf; p++; }
  const char *e = strchr(p, ',');
  size_t l = e ? (size_t)(e - p) : strlen(p);
  if (l >= n) l = n - 1;
  memcpy(buf, p, l); buf[l] = '\0';
  return buf;
}

/* The annotation that pinned a slot, as FILE:LINE, or NULL when none did
   (the pin is an --rbs seed's). A contradiction found later names the
   annotation, which is what the program's reader wrote; a slot both pin
   agrees on names the annotation too. `param` < 0 asks about the return. */
static const char *inline_pin_at_method(const Compiler *c, const Scope *s, int param) {
  if (!c->rbs) return NULL;
  char f[128];
  for (int i = 0; s && i < c->rbs->n_inline_pins; i++) {
    const InlinePin *p = &c->rbs->inline_pins[i];
    if (!p->s || p->def_node != s->def_node) continue;
    const char *tok = param < 0 ? p->ret : inline_field(p->params, param, f, sizeof f);
    if (tok && *tok && !seed_pins_nothing(tok)) return p->where;
  }
  return NULL;
}

static const InlinePin *inline_pin_of_ivar(const Compiler *c, int ci, const char *ivar) {
  if (!c->rbs) return NULL;
  const char *a = ivar[0] == '@' ? ivar + 1 : ivar;
  for (int i = 0; i < c->rbs->n_inline_pins; i++) {
    const InlinePin *p = &c->rbs->inline_pins[i];
    if (p->s || !p->ivar || p->ci != ci) continue;
    if (sp_streq(p->ivar[0] == '@' ? p->ivar + 1 : p->ivar, a)) return p;
  }
  return NULL;
}

static const char *inline_pin_at_ivar(const Compiler *c, int ci, const char *ivar) {
  const InlinePin *p = inline_pin_of_ivar(c, ci, ivar);
  return p ? p->where : NULL;
}

/* Deferred family returns arrive after external ivar declarations. Check the
   original declaration, including an inherited slot, before an implicit reader
   pin can replace either its representation or its contradiction-check record. */
static int seed_reader_ivar_agrees(Compiler *c, Scope *s, const char *ivar, TyKind rt) {
  int decl_ci;
  TyKind declared = class_rbs_orig_ivar_type(c, s->class_id, ivar, s->is_cmethod, &decl_ci);
  /* (then the other side's: the class object's variable and an instance's
     of one name are laid out from one type entry of the class) */
  if (declared == TY_UNKNOWN || declared == rt)
    declared = class_rbs_orig_ivar_type(c, s->class_id, ivar, !s->is_cmethod, &decl_ci);
  if (declared == TY_UNKNOWN || declared == rt) return 1;
  const char *file; int line;
  seed_node_loc(c->nt, s->def_node, &file, &line);
  fprintf(stderr, "spinel: %s:%d: --rbs seed contradicted: the return declaration of %s%s%s "
                  "disagrees with the declared type of %s %s\n",
          file, line, c->classes[s->class_id].name, s->is_cmethod ? "." : "#", s->name,
          c->classes[decl_ci].name, ivar);
  rbs_state(c)->inline_rbs_bad = 1;
  return 0;
}

/* A fact about to be applied -- a .rbs seed line (rbs_where is its position,
   "" when the extractor gave none), or another annotation (from_rbs 0) --
   against every annotation already pinned on the same slot: the method
   (class, singleton or not, name: every definition of it, in any opening of
   the class) or the ivar of a class. They must agree; a disagreement is
   reported naming both and fails the compile once every fact has been read. */
static int inline_pin_agrees(Compiler *c, Scope *s, int ci, const char *ivar, const char *ret,
                             const char *params, const char *where, int from_rbs) {
  if (!c->rbs) return 1;
  for (int i = 0; i < c->rbs->n_inline_pins; i++) {
    InlinePin *p = &c->rbs->inline_pins[i];
    const char *what = NULL;
    char wbuf[64];
    if (s && p->s && p->s->class_id == s->class_id && !p->s->is_cmethod == !s->is_cmethod &&
        p->s->name && s->name && sp_streq(p->s->name, s->name)) {
      if (!inline_tok_same(p->ret, ret)) what = "the return type";
      else {
        /* slot by slot: an --rbs seed names its keywords (`a:int`), an
           annotation's fields follow the def; both resolve to a parameter */
        char fa[256], fb[256];   /* (a keyword name of up to 127 bytes, its type a union token of up to 120) */
        int nf = seed_nfields(p->params), nb = seed_nfields(params);
        int nk = s->nparams > nf ? s->nparams : nf;
        if (nb > nk) nk = nb;
        for (int k = 0; k < nk && !what; k++) {
          if (!inline_tok_same(seed_type_of_param(s, p->params, k, fa, sizeof fa), seed_type_of_param(s, params, k, fb, sizeof fb))) {
            if (k < s->nparams && s->pnames[k]) snprintf(wbuf, sizeof wbuf, "the type of parameter `%s`", s->pnames[k]);
            else snprintf(wbuf, sizeof wbuf, "the type of parameter %d", k + 1);
            what = wbuf;
          }
        }
      }
    }
    else if (!s && ivar && p->ivar && p->ci == ci) {
      char iv[300];
      snprintf(iv, sizeof iv, "%s%s", ivar[0] == '@' ? "" : "@", ivar);
      char pv[300];
      snprintf(pv, sizeof pv, "%s%s", p->ivar[0] == '@' ? "" : "@", p->ivar);
      if (sp_streq(iv, pv) && !inline_tok_same(p->ret, ret)) what = "the type";
    }
    if (!what) continue;
    const char *cn = (s ? s->class_id : ci) >= 0 ? c->classes[s ? s->class_id : ci].name : NULL;
    const char *slot = s ? (s->name ? s->name : "?") : p->ivar;
    const char *sep = s ? (s->is_cmethod ? "." : "#") : " ";
    if (from_rbs)
      fprintf(stderr, "spinel: %s: inline RBS: %s of %s%s%s disagrees with the .rbs signature at %s\n"
                      "  the two must say the same thing; correct one, or remove it\n",
              p->where, what, cn ? cn : "", sep, slot, where[0] ? where : "(a .rbs file)");
    else
      fprintf(stderr, "spinel: %s: inline RBS: %s of %s%s%s disagrees with another annotation at %s\n"
                      "  the two must say the same thing; correct one, or remove it\n",
              where, what, cn ? cn : "", sep, slot, p->where);
    rbs_state(c)->inline_rbs_bad = 1;
    return 0;
  }
  return 1;
}

static void inline_warn(const char *where, const char *fmt, const char *a, const char *b) {
  fprintf(stderr, "spinel: %s: warning: inline RBS: ", where);
  fprintf(stderr, fmt, a ? a : "", b ? b : "");
  fputc('\n', stderr);
}

/* FILE:LINE of a node's annotation, and FILE:LINE:COL for a warning
   about it: the position the parser's own warnings carry */
static void inline_where(const NodeTable *nt, int id, char *buf, size_t n) {
  const char *f = nt_file_path(nt, (int)nt_int(nt, id, "rbs_file", 0));
  snprintf(buf, n, "%s:%lld", f ? f : "?", nt_int(nt, id, "rbs_line", 0));
}

static void inline_head(const NodeTable *nt, int id, char *buf, size_t n) {
  inline_where(nt, id, buf, n);
  long long col = nt_int(nt, id, "rbs_col", 0);
  size_t l = strlen(buf);
  if (col > 0 && l < n) snprintf(buf + l, n - l, ":%lld", col);
}

/* A tag as the comment spelled it (`Time`, `Array[Time]`), from the node's
   rbs_names; a tag is never shown to the program's reader. */
static const char *inline_spelling(const NodeTable *nt, int id, const char *tok, char *buf, size_t n) {
  const char *names = nt_str(nt, id, "rbs_names");
  size_t tl = tok ? strlen(tok) : 0;
  for (const char *e = names; e && *e && tl; ) {
    const char *nl = strchr(e, '\n');
    size_t el = nl ? (size_t)(nl - e) : strlen(e);
    if (el > tl && e[tl] == '=' && !strncmp(e, tok, tl)) {
      snprintf(buf, n, "`%.*s`", (int)(el - tl - 1), e + tl + 1);
      return buf;
    }
    e = nl ? nl + 1 : NULL;
  }
  snprintf(buf, n, "a type it names");
  return buf;
}

/* The node of the definition that answers calls to the method `ms`
   defines, when that is not `ms`'s own: a later definition of the name in
   the same class replaces an earlier one (comp_method_in_class keeps the
   last), whatever form it takes -- a `def`, a `def` in a class_eval block,
   a `define_method` call. -1 when `ms` is the live one. */
static int inline_replacing_def(Compiler *c, Scope *ms) {
  if (!ms->name) return -1;
  mtab_enter(c);   /* (construction: it reads the program's own defs to number or judge them, no call asks) */
  int li = ms->is_cmethod ? comp_cmethod_in_class(c, ms->class_id, ms->name)
                          : comp_method_in_class(c, ms->class_id, ms->name);
  mtab_leave(c);
  int dn = li >= 0 ? c->scopes[li].def_node : -1;
  return dn >= 0 && dn != ms->def_node ? dn : -1;
}

/* Does the annotation on def node `id` apply: the parser kept a signature
   for it, its method was found, and every
   type it names pins something in this program? The one test of "applied"
   for a method annotation, asked of the annotated def itself and of a later
   definition that replaces it, so the two answers cannot differ. `ms` gets
   the def's Scope (NULL when not found); `bad`, when not applicable for a
   type, gets that type's tag. */
enum { INLINE_DEF_NOT_FOUND, INLINE_DEF_BAD_TYPE, INLINE_DEF_APPLIES };
static int inline_def_applicable(Compiler *c, const NodeTable *nt, int id, Scope **ms, char *bad, size_t n) {
  *ms = NULL;
  bad[0] = '\0';
  if (nt_kind(nt, id) != NK_DefNode || !nt_int(nt, id, "rbs_line", 0)) return INLINE_DEF_NOT_FOUND;
  for (int si = 1; si < c->nscopes && !*ms; si++) if (c->scopes[si].def_node == id) *ms = &c->scopes[si];
  if (!*ms) return INLINE_DEF_NOT_FOUND;
  const char *ret = nt_str(nt, id, "rbs_ret"), *params = nt_str(nt, id, "rbs_params");
  if (!inline_seed_tok_ok(c, ret)) { snprintf(bad, n, "%s", ret); return INLINE_DEF_BAD_TYPE; }
  for (int f = 0; f < seed_nfields(params); f++)
    if (!inline_seed_tok_ok(c, inline_field(params, f, bad, n))) return INLINE_DEF_BAD_TYPE;
  bad[0] = '\0';
  return INLINE_DEF_APPLIES;
}

/* The method name an annotation's reader wrote: an Enumerable method's
   per-site copy (`__enum_sole__send`, `__enum_sole__3`) and its generic
   definition (`__enum_sole`) carry the def's annotation under the name the
   desugar gave them. */
static const char *inline_user_name(const char *name, char *buf, size_t n) {
  if (!name || strncmp(name, "__enum_", 7) != 0) return name;
  snprintf(buf, n, "%s", name + 7);
  char *t = strstr(buf, "__");
  if (t && t > buf) {
    const char *r = t + 2;
    int digits = *r != '\0';
    for (const char *q = r; *q; q++) if (*q < '0' || *q > '9') digits = 0;
    if (digits || sp_streq(r, "send")) *t = '\0';
  }
  return buf;
}

/* Has the annotation at `head` been reported already? Records it if not.
   A def the desugar copies (an Enumerable method's per-site copies) carries
   its annotation on every copy: one verdict per comment is enough. */
static int inline_warned_before(char ***seen, int *n, const char *head) {
  for (int i = 0; i < *n; i++) if (sp_streq((*seen)[i], head)) return 1;
  *seen = sp_xrealloc(*seen, sizeof(char *) * (size_t)(*n + 1));
  (*seen)[(*n)++] = sp_xstrdup(head);
  return 0;
}

void apply_inline_rbs(Compiler *c) {
  const NodeTable *nt = c->nt;
  int any = 0;
  for (int r = 0; r < nt_nroots(nt) && !any; r++)   /* each file's root says whether it has one */
    any = nt_root(nt, r) >= 0 && nt_int(nt, nt_root(nt, r), "rbs_any", 0);
  if (!any) return;
  /* the annotations a def still carries: a node blanked by a desugar whose
     copies carry its annotation (an Enumerable method's generic definition)
     is reported through them */
  char **live = NULL, **seen = NULL;
  int nlive = 0, nseen = 0;
  for (int id = 0; id < nt->count; id++)
    if (nt_kind(nt, id) == NK_DefNode && nt_int(nt, id, "rbs_line", 0)) {
      char h[300];
      inline_head(nt, id, h, sizeof h);
      inline_warned_before(&live, &nlive, h);
    }
  for (int id = 0; id < nt->count; id++) {
    if (!nt_int(nt, id, "rbs_line", 0) && !nt_str(nt, id, "rbs_ivars")) continue;
    char where[300], head[300], spell[300];
    inline_where(nt, id, where, sizeof where);
    inline_head(nt, id, head, sizeof head);
    NodeKind k = nt_kind(nt, id);
    const char *ivt = nt_str(nt, id, "rbs_ivar");
    if (k == NK_DefNode) {
      const char *ret = nt_str(nt, id, "rbs_ret"), *params = nt_str(nt, id, "rbs_params");
      char ubuf[256];
      const char *name = inline_user_name(nt_str(nt, id, "name"), ubuf, sizeof ubuf);
      const char *folded = nt_str(nt, id, "folded_into_object");
      Scope *ms = NULL, *rs = NULL;
      char bad[128], rbad[128];
      int app = inline_def_applicable(c, nt, id, &ms, bad, sizeof bad);
      int rep = app == INLINE_DEF_APPLIES ? inline_replacing_def(c, ms) : -1;
      if (app != INLINE_DEF_APPLIES && inline_warned_before(&seen, &nseen, head)) { /* reported through another copy */ }
      else if (app == INLINE_DEF_NOT_FOUND && folded) {
        /* desugar_object_method_builtin_overrides moved the body into Object's def */
        char into[300];
        snprintf(into, sizeof into, "%s branch of Object#%s", folded, name);
        inline_warn(head, "the signature of `%s` is not applied: its body runs as the %s, whose signature is the one that applies", name, into);
      }
      else if (app == INLINE_DEF_NOT_FOUND) inline_warn(head, "the signature of `%s` is not applied: its method was not found after the parse%s", name, "");
      else if (app == INLINE_DEF_BAD_TYPE) inline_warn(head, "the signature of `%s` is not applied: %s names no type Spinel can pin", name,
                                                      inline_spelling(nt, id, bad, spell, sizeof spell));
      else if (rep >= 0 && inline_def_applicable(c, nt, rep, &rs, rbad, sizeof rbad) != INLINE_DEF_APPLIES) {
        /* the annotated def never runs, and the one that does carries no
           applied annotation of its own (none, one the parser ignored, or
           one whose types pin nothing here): applying the signature to
           either would be wrong. A replacement whose annotation applies must
           agree with this one, as two openings of a class must
           (inline_pin_agrees). */
        const char *rf = nt_file_path(nt, (int)nt_int(nt, rep, "node_file", 0));
        char rw[300];
        snprintf(rw, sizeof rw, "%s:%lld", rf ? rf : "?", nt_int(nt, rep, "node_line", 0));
        inline_warn(head, "the signature of `%s` is not applied: a later definition without an applied annotation, at %s, replaces this one", name, rw);
      }
      else {
        if (!inline_pin_agrees(c, ms, -1, NULL, ret, params, where, 0)) continue;
        /* A replaced definition participates in signature agreement, but its
           body must not pin a backing ivar that the live definition never reads. */
        if (rep < 0) {
          char *pcopy = params ? sp_xstrdup(params) : NULL;
          seed_declared_method(c, ms, ret, pcopy, where, head, 0);
          free(pcopy);
          seed_module_function_copies(c, ms, ret, params, where, head, 0);
          seed_mixin_copies(c, ms, ret, params, where, head, 0);
          /* and the module's own class-side copy, from `extend self` (a
             scope of another name made from the def, the `__to_enum_m`
             generator of a `to_enum(:m)`, answers what its own body does) */
          for (int si = 1; si < c->nscopes; si++) {
            Scope *s = &c->scopes[si];
            if (s == ms || s->def_node != id || s->class_id != ms->class_id || !sp_streq(s->name, ms->name)) continue;
            pcopy = params ? sp_xstrdup(params) : NULL;
            seed_method(c, s, method_in_override_family(c, ms->class_id, ms->name, ms->is_cmethod) ? NULL : ret,
                        pcopy, where, head, 0, 0);
            free(pcopy);
          }
        }
        inline_pin_record(c, ms, -1, NULL, ret, params, where, head);
      }
    }
    else if (ivt && k == NK_CallNode) {
      int ci = c->node_cbody[id];
      if (ci < 0 || ci >= c->nclasses) { inline_warn(head, "this annotation is not applied: no class was found for it%s%s", "", ""); continue; }
      if (!inline_seed_tok_ok(c, ivt) && seed_obj_array_class(c, ivt) < 0 && !seed_nested_array_req(ivt)) {
        inline_warn(head, "this type is not applied: %s names no type Spinel can pin%s",
                    inline_spelling(nt, id, ivt, spell, sizeof spell), ""); continue;
      }
      {
        int an = nt_ref(nt, id, "arguments"), n = 0, nsym = 0;
        const int *av = an >= 0 ? nt_arr(nt, an, "arguments", &n) : NULL;
        for (int j = 0; j < n; j++) {
          const char *sym = nt_str(nt, av[j], "value");
          if (nt_kind(nt, av[j]) != NK_SymbolNode || !sym) continue;
          nsym++;
          const char *ivn = NULL;
          ivn = ivar_name_of(sym);
          if (!inline_pin_agrees(c, NULL, ci, ivn, ivt, NULL, where, 0)) continue;
          seed_class_ivar(c, ci, ivn, ivt);
          inline_pin_record(c, NULL, ci, ivn, ivt, NULL, where, head);
        }
        if (!nsym) inline_warn(head, "this type is not applied: the call names no attribute Spinel can see%s%s", "", "");
      }
    }
    else if (nt_int(nt, id, "rbs_line", 0) && !inline_warned_before(&live, &nlive, head)) {
      /* every fact the parser wrote is applied or reported: one on a node
         an earlier pass rewrote into another kind would otherwise be lost */
      inline_warn(head, "this annotation is not applied: its declaration became a %s before types were read%s",
                  nt_type(nt, id) ? nt_type(nt, id) : "node", "");
    }
    if (nt_str(nt, id, "rbs_ivars")) {
      int ci = (nt_is_class_or_mod_kind(k)) ? elab_header_class(c, id, NULL, NULL) : c->node_cbody[id];
      char *list = sp_xstrdup(nt_str(nt, id, "rbs_ivars"));
      for (char *e = strtok(list, ","); e; e = strtok(NULL, ",")) {
        /* @x=<tag>@<line>@<file>@<col> */
        char *eq = strchr(e, '='), *at1 = eq ? strchr(eq, '@') : NULL, *at2 = at1 ? strchr(at1 + 1, '@') : NULL;
        char *at3 = at2 ? strchr(at2 + 1, '@') : NULL;
        if (!eq || !at1 || !at2) continue;
        *eq = '\0'; *at1 = '\0'; *at2 = '\0';
        if (at3) *at3 = '\0';
        const char *f = nt_file_path(nt, atoi(at2 + 1));
        snprintf(where, sizeof where, "%s:%s", f ? f : "?", at1 + 1);
        if (at3 && atoi(at3 + 1) > 0) snprintf(head, sizeof head, "%s:%d", where, atoi(at3 + 1));
        else snprintf(head, sizeof head, "%s", where);
        if (ci < 0 || ci >= c->nclasses) { inline_warn(head, "the declaration of %s is not applied: no class was found for it%s", e, ""); continue; }
        if (!inline_seed_tok_ok(c, eq + 1) && seed_obj_array_class(c, eq + 1) < 0 && !seed_nested_array_req(eq + 1)) {
          inline_warn(head, "the declaration of %s is not applied: %s names no type Spinel can pin", e,
                      inline_spelling(nt, id, eq + 1, spell, sizeof spell)); continue;
        }
        if (!inline_pin_agrees(c, NULL, ci, e, eq + 1, NULL, where, 0)) continue;
        seed_class_ivar(c, ci, e, eq + 1);
        inline_pin_record(c, NULL, ci, e, eq + 1, NULL, where, head);
      }
      free(list);
    }
  }
  for (int i = 0; i < nlive; i++) free(live[i]);
  for (int i = 0; i < nseen; i++) free(seen[i]);
  free(live); free(seen);
}

/* A seed that names a class (`@memory: Bus`, `Array[Bus]`) the program has
   none of is ignored like any untyped seed, so say which one: an unqualified
   name the extractor could not resolve against the signatures' own
   declarations otherwise drops without a word. */
static void seed_warn_unknown_class(Compiler *c, int ci, const char *sep,
                                    const char *slot, const char *tok) {
  if (!tok || strncmp(tok, "obj_", 4) != 0) return;
  char nm[256];
  snprintf(nm, sizeof nm, "%s", tok + 4);
  size_t n = strlen(nm);
  if (n && nm[n - 1] == '?') nm[--n] = '\0';
  if (n > 10 && sp_streq(nm + n - 10, "_ptr_array")) nm[n - 10] = '\0';
  /* (a builtin with a kind of its own, under Thread's path too:
     `Thread::Mutex`, and Monitor where it is a Mutex) */
  if (builtin_class_id(nm) || seed_builtin_kind(nm) != TY_UNKNOWN || seed_class_index(c, nm) >= 0) return;
  fprintf(stderr, "warning: --rbs: %s%s%s: %s names no class of the program; the seed is ignored\n",
          ci >= 0 ? class_ruby_name(c, ci) : "", ci >= 0 ? sep : "", slot, nm);
}

static void seed_warn_unknown_classes(Compiler *c, int ci, const char *sep,
                                      const char *meth, const char *ret, const char *ptypes) {
  seed_warn_unknown_class(c, ci, sep, meth, ret);
  for (const char *p = ptypes; p && *p; ) {
    const char *e = strchr(p, ',');
    size_t len = e ? (size_t)(e - p) : strlen(p);
    char field[256];
    snprintf(field, sizeof field, "%.*s", (int)len, p);
    char name[256];
    seed_warn_unknown_class(c, ci, sep, meth, seed_field_split(field, name, sizeof name));
    p = e ? e + 1 : NULL;
  }
}

/* A module method's --rbs signature, applied to the copies of the method
   once the whole seed input is read (seed_mixin_copies): a copy that its
   own class's signature seeds, on a line ahead of the module's or after
   it, then has that signature alone. Applied as it was read, the module's
   pins stayed on a copy whose class's signature came later and gave no pin
   of its own for a slot (an Array of objects is a hint). */
typedef struct { int si; char *ret, *params, *src; } SeedMixinDeferred;
static void seed_mixin_defer(SeedMixinDeferred **v, int *n, int *cap, Compiler *c, const Scope *ms,
                             const char *ret, const char *params, const char *src) {
  if (!ms || ms->is_module_function || ms->def_node < 0) return;
  if (ms->is_include_copy || ms->is_extend_copy || ms->is_prepend_copy || ms->origin_module_ci) return;
  SP_VEC_ENSURE(*v, *cap, *n + 1, 8);
  SeedMixinDeferred *d = &(*v)[(*n)++];
  d->si = (int)(ms - c->scopes);
  d->ret = ret ? sp_xstrdup(ret) : NULL;
  d->params = params ? sp_xstrdup(params) : NULL;
  d->src = sp_xstrdup(src ? src : "");
}

/* The return a signature has for the module method of def node def_node:
   an inline annotation's, or a --rbs signature's among the deferred ones
   (g_mixd, while apply_rbs_seeds applies them). */
static const SeedMixinDeferred *g_mixd = NULL;
static int g_nmixd = 0;
/* The returns the --rbs seed file has for the methods of the program, by def
   node, read ahead of the inline pass (seed_file_rets): an inline signature
   is applied before the file is, and a module reader's inline return is
   held against a --rbs return on the class's other side all the same. */
typedef struct { int si; int def_node; char *ret; } SeedFileRet;
static SeedFileRet *g_seed_rets = NULL;
static int g_n_seed_rets = 0, g_seed_rets_read = 0;
static void seed_file_rets(Compiler *c) {
  if (g_seed_rets_read) return;
  g_seed_rets_read = 1;
  const char *path = g_opt_rbs_seed;
  FILE *f = path && *path ? fopen(path, "rb") : NULL;
  if (!f) return;
  int cur_ci = -1, cap = 0;
  /* (getline: a signature of many class unions passes any fixed line size) */
  char *line = NULL; size_t linecap = 0;
  while (getline(&line, &linecap, f) >= 0) {
    size_t L = strlen(line);
    while (L && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = '\0';
    char *a1 = strchr(line, ' ');
    if (!a1) continue;
    *a1++ = '\0';
    char *a2 = strchr(a1, ' ');
    if (a2) { *a2++ = '\0'; char *a3 = strchr(a2, ' '); if (a3) *a3 = '\0'; }
    if (sp_streq(line, "class")) { cur_ci = sp_streq(a1, "Object") ? -1 : seed_class_index(c, a1); continue; }
    int cm = sp_streq(line, "cmeth");
    if ((!cm && !sp_streq(line, "meth")) || !a2 || cur_ci < 0) continue;
    Scope *ms = find_method_scope(c, cur_ci, a1, cm);
    if (!ms || ms->def_node < 0) continue;
    SP_VEC_ENSURE(g_seed_rets, cap, g_n_seed_rets + 1, 8);
    g_seed_rets[g_n_seed_rets].si = (int)(ms - c->scopes);
    g_seed_rets[g_n_seed_rets].def_node = ms->def_node;
    g_seed_rets[g_n_seed_rets++].ret = sp_xstrdup(a2);
  }
  free(line);
  fclose(f);
}
static void seed_file_rets_free(void) {
  for (int i = 0; i < g_n_seed_rets; i++) free(g_seed_rets[i].ret);
  free(g_seed_rets);
  g_seed_rets = NULL; g_n_seed_rets = 0; g_seed_rets_read = 0;
}
/* Return type declared for mixin copy o: a copy-specific signature on o
   wins over the originating module method's inline or --rbs signature;
   copy-specific signatures on sibling classes are ignored. */
static const char *mixin_sig_ret(Compiler *c, const Scope *o) {
  if (!o || o->def_node < 0) return NULL;
  int osi = (int)(o - c->scopes);
  seed_file_rets(c);
  for (int i = 0; i < g_n_seed_rets; i++)
    if (g_seed_rets[i].si == osi) return g_seed_rets[i].ret;
  /* (an inline signature that is not applied, one with a type no class of
     the program has, is no signature of the method) */
  const char *r = nt_str(c->nt, o->def_node, "rbs_ret");
  if (r) {
    Scope *ms = NULL; char bad[128];
    if (inline_def_applicable(c, c->nt, o->def_node, &ms, bad, sizeof bad) == INLINE_DEF_APPLIES) return r;
  }
  for (int i = 0; i < g_nmixd; i++) {
    const Scope *ms = &c->scopes[g_mixd[i].si];
    if (!scope_is_mixin_copy(ms) && ms->def_node == o->def_node && g_mixd[i].ret) return g_mixd[i].ret;
  }
  for (int i = 0; i < g_n_seed_rets; i++) {
    const Scope *ms = &c->scopes[g_seed_rets[i].si];
    if (!scope_is_mixin_copy(ms) && g_seed_rets[i].def_node == o->def_node) return g_seed_rets[i].ret;
  }
  return NULL;
}

void apply_rbs_seeds(Compiler *c, const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return;
  SeedMixinDeferred *mixd = NULL; int nmixd = 0, capmixd = 0;
  ANameHash decl_index = {0};
  SeedDecl *decls = NULL; int ndecls = 0, capdecls = 0;
  char *cur_cname = NULL;   /* the whole name (seed_decl_note keys methods by it) */
  int cur_ci = -1;       /* current class index; -2 = top level (Object) */
  char src[512] = "";    /* `src FILE:LINE` (--positions): where the next seed is from */
  /* (getline: a signature of many class unions passes any fixed line size) */
  char *line = NULL; size_t linecap = 0;
  while (getline(&line, &linecap, f) >= 0) {
    size_t L = strlen(line);
    while (L && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = '\0';
    if (L == 0) continue;
    /* split into keyword + up to 3 fields (the 3rd holds the rest of line) */
    char *kw = line, *a1 = NULL, *a2 = NULL, *a3 = NULL;
    char *s1 = strchr(line, ' ');
    if (s1) {
      *s1 = '\0'; a1 = s1 + 1;
      char *s2 = strchr(a1, ' ');
      if (s2) {
        *s2 = '\0'; a2 = s2 + 1;
        char *s3 = strchr(a2, ' ');
        if (s3) { *s3 = '\0'; a3 = s3 + 1; }
      }
    }
    if (sp_streq(kw, "class")) {
      free(cur_cname); cur_cname = sp_xstrdup(a1 ? a1 : "");
      if (a1 && sp_streq(a1, "Object")) cur_ci = -2;
      else cur_ci = a1 ? seed_class_index(c, a1) : -1;
      src[0] = '\0';
    }
    else if (sp_streq(kw, "ivar") && a1 && a2 && cur_ci >= 0) {
      if (!inline_pin_agrees(c, NULL, cur_ci, a1, a2, NULL, src, 1)) continue;
      seed_warn_unknown_class(c, cur_ci, a1[0] == '@' ? " " : " @", a1, a2);
      seed_class_ivar(c, cur_ci, a1, a2);
    }
    else if (sp_streq(kw, "meth") && a1 && a2) {
      seed_decl_note(&decls, &ndecls, &capdecls, &decl_index, "meth", cur_cname, a1, a2, a3);
      int class_id = (cur_ci == -2) ? -1 : cur_ci;
      if (cur_ci == -2 || cur_ci >= 0) {
        Scope *ms = find_method_scope(c, class_id, a1, 0);
        if (ms && !inline_pin_agrees(c, ms, -1, NULL, a2, a3, src, 1)) continue;
        if (ms) seed_warn_unknown_classes(c, class_id, "#", a1, a2, a3);
        if (ms && (ms->is_include_copy || ms->is_extend_copy || ms->is_prepend_copy || ms->origin_module_ci)) ms->rbs_own_sig = 1;
        seed_declared_method(c, ms, a2, a3, src, NULL, 1);
        seed_module_function_copies(c, ms, a2, a3, src, NULL, 1); seed_mixin_defer(&mixd, &nmixd, &capmixd, c, ms, a2, a3, src);
      }
    }
    else if (sp_streq(kw, "cmeth") && a1 && a2 && cur_ci >= 0) {
      seed_decl_note(&decls, &ndecls, &capdecls, &decl_index, "cmeth", cur_cname, a1, a2, a3);
      Scope *ms = find_method_scope(c, cur_ci, a1, 1);
      if (ms && !inline_pin_agrees(c, ms, -1, NULL, a2, a3, src, 1)) continue;
      if (ms) seed_warn_unknown_classes(c, cur_ci, ".", a1, a2, a3);
      if (ms && (ms->is_include_copy || ms->is_extend_copy || ms->is_prepend_copy || ms->origin_module_ci)) ms->rbs_own_sig = 1;
      seed_declared_method(c, ms, a2, a3, src, NULL, 1);
      seed_module_function_copies(c, ms, a2, a3, src, NULL, 1); seed_mixin_defer(&mixd, &nmixd, &capmixd, c, ms, a2, a3, src);
    }
    else if (sp_streq(kw, "src") && a1) {
      snprintf(src, sizeof src, "%s", a1);   /* --positions: the .rbs line the next seed is from */
    }
  }
  free(line);
  free(cur_cname);
  fclose(f);
  g_mixd = mixd; g_nmixd = nmixd;
  for (int i = 0; i < nmixd; i++)
    seed_mixin_copies(c, &c->scopes[mixd[i].si], mixd[i].ret, mixd[i].params, mixd[i].src, NULL, 1);
  g_mixd = NULL; g_nmixd = 0;
  seed_file_rets_free();
  for (int i = 0; i < nmixd; i++) { free(mixd[i].ret); free(mixd[i].params); free(mixd[i].src); }
  free(mixd);
  for (int i = 0; i < ndecls; i++) { free(decls[i].key); free(decls[i].sig); }
  anh_free(&decl_index);
  free(decls);
}


/* Representation family of a settled type: 1 for a flat scalar in a machine
   register, 2 for a heap pointer. 0 for anything the check must not judge --
   poly and unknown (no static claim), nil (a literal nil is legal in every
   slot), bigint (int converts at the boundary), a by-value object or a
   shared-string handle (neither is a plain pointer). */
static int seed_repr_family(Compiler *c, TyKind t) {
  switch (t) {
    case TY_INT: case TY_FLOAT: case TY_BOOL: case TY_SYMBOL: return 1;
    case TY_STRING: case TY_PROC: return 2;
    default: break;
  }
  if (ty_is_array(t) || ty_is_hash(t)) return 2;
  if (ty_is_object(t) && !comp_ty_value_obj(c, t)) return 2;
  return 0;
}

/* Within the pointer family the representations still differ, with no
   conversion between them: an Array, a Hash and a String are three different
   layouts. Anything else that is a pointer (a Proc, an object -- which may
   carry to_s / to_ary conversions the emitter knows) is left unjudged. */
static int seed_ptr_kind(TyKind t) {
  if (ty_is_array(t)) return 1;
  if (ty_is_hash(t))  return 2;
  if (t == TY_STRING) return 3;
  return 0;
}

/* The value a call's keyword hash gives the keyword `name`, when exactly one
   element names it by a literal symbol; -1 otherwise. */
static int seed_kwarg_value(const NodeTable *nt, int kwh, const char *name) {
  int en = 0;
  const int *elems = nt_arr(nt, kwh, "elements", &en);
  int found = -1, hits = 0;
  for (int e = 0; elems && e < en; e++) {
    int key = nt_ref(nt, elems[e], "key");
    int val = nt_ref(nt, elems[e], "value");
    if (key < 0 || val < 0 || nt_kind(nt, key) != NK_SymbolNode) continue;
    const char *kn = nt_str(nt, key, "value");
    if (kn && sp_streq(kn, name)) { found = val; hits++; }
  }
  return hits == 1 ? found : -1;
}

/* 1 iff a value of type `val` placed in a slot the seed pinned to `slot` would
   be REINTERPRETED rather than converted -- the whole point of the rule. `ret`
   selects the wider judgement a return slot allows (see seed_ret_family). */
/* The values a returned expression `v` answers with: a conditional's
   branches (`f ? "s" : 1`, an if, unless, case, case/in, begin, rescue
   modifier, or the operands of `||` and `&&`) each in turn, since each
   returns on its own, converted to the method's type. The whole
   conditional is the boxed union of its branches, which makes no claim. A
   conditional with no else lists the branches it has; a branch that is
   missing answers nil, which every slot holds. An `||` or `&&` is a site
   of its own as well, the type it has as a whole; reach[] says which truth
   values a site answers with: the left of `||` only a truthy one, the left
   of `&&` only a falsy one (VPR_*). */
typedef struct {
  int *sites, *n, cap;
  unsigned *reach;
} SeedSites;
static int seed_ret_site(const VpLeaf *leaf, void *ud) {
  SeedSites *s = ud;
  if (leaf->kind == VPK_NIL) return 0;
  s->reach[*s->n] = leaf->reach;
  s->sites[(*s->n)++] = leaf->node;
  return *s->n >= s->cap;
}
static void seed_ret_branch_sites(const NodeTable *nt, int v, int *sites, unsigned *reach, int *n, int cap) {
  SeedSites s = { sites, n, cap, reach };
  if (v < 0 || *n >= cap) return;
  for_each_value_position(nt, v, VP_AND_LEFT | VP_LOGIC_NODES | VPS_ALL, seed_ret_site, &s);
}
static int seed_ret_family(Compiler *c, TyKind t);
static int seed_ret_kind(TyKind t);
static int seed_contradicts(Compiler *c, TyKind slot, TyKind val, int ret);
/* See analyze_internal.h. */
int replaced_ret_seed_gives_way(Compiler *c, int si) {
  Scope *s = &c->scopes[si];
  if (!s->ret_rbs_seeded || !s->replaced || s->body < 0) return 0;
  const NodeTable *nt = c->nt;
  /* each value the method can answer, as the contradiction pass reads them: two that join to a box hide either */
  int sites[64]; unsigned reach[64]; int n = 0;
  seed_ret_branch_sites(nt, s->body, sites, reach, &n, 64);
  NT_FOREACH_KIND(nt, NK_ReturnNode, id) {
    if (n >= 64) break;
    if (c->nscope[id] != si || return_in_lambda(c, id)) continue;
    int an; const int *av = nt_call_args(nt, id, &an);
    if (av && an == 1) seed_ret_branch_sites(nt, av[0], sites, reach, &n, 64);
  }
  int bad = 0;
  for (int k = 0; k < n && !bad; k++) bad = seed_contradicts(c, s->ret, infer_type(c, sites[k]), 1);
  if (!bad) return 0;
  s->ret_rbs_seeded = 0;
  s->ret_rbs_nilable = 0;
  return 1;
}
static int seed_contradicts(Compiler *c, TyKind slot, TyKind val, int ret) {
  /* an IO slot is an sp_File *, which no conversion makes of an object
     (Spinel refuses a subclass of IO, and a bundled class's value is not a
     stream) */
  if (!ret && slot == TY_IO && ty_is_object(val)) return 1;
  int fs = ret ? seed_ret_family(c, slot) : seed_repr_family(c, slot);
  int fv = ret ? seed_ret_family(c, val)  : seed_repr_family(c, val);
  if (!fs || !fv) return 0;
  if (fs != fv) return 1;
  /* Two objects at a RETURN: a subclass in an ancestor's slot is legitimate,
     but an ancestor (or an unrelated class) in a subclass's slot is a pointer
     the declared C return type cannot hold, and cc refused it (#7278). */
  if (ret && ty_is_object(slot) && ty_is_object(val) && slot != val) {
    int cs = ty_object_class(slot), cv = ty_object_class(val);
    if (cs < 0 || cs >= c->nclasses || cv < 0 || cv >= c->nclasses) return 0;
    if (is_descendant(c, cv, cs)) return 0;
    /* A module's `self` is the object of a class that includes the module.
       A slot of such a class holds it when every class that includes the
       module is that class or one under it: `def attach = self` in Widget,
       declared `-> Widget::Gadget?` where only Gadget includes Widget
       (#9161). Another includer's object would not fit the slot. */
    if (comp_class_is_module(c, &c->classes[cv])) {
      int any = 0;
      for (int k = 0; k < c->nclasses; k++) {
        if (k == cv || comp_class_is_module(c, &c->classes[k]) || !comp_mixes_in(c, k, cv, 0)) continue;
        if (!is_descendant(c, k, cs)) return 1;
        any = 1;
      }
      if (any) return 0;
    }
    return 1;
  }
  int ks = ret ? seed_ret_kind(slot) : seed_ptr_kind(slot);
  int kv = ret ? seed_ret_kind(val)  : seed_ptr_kind(val);
  /* Two HASHES differ convertibly in their VALUE kind -- the emitter rebuilds
     one variant from another -- but never in their KEY kind. A Symbol-keyed
     hash can never satisfy a `Hash[String, ...]` slot, and passing that
     pointer unconverted had a Symbol dereferenced as a char * (#3975). A poly
     key holds either, so it is not a clash. */
  if (fs == 2 && ks == 2 && kv == 2) {
    TyKind kslot = ty_hash_key(slot), kval = ty_hash_key(val);
    return kslot != kval && kslot != TY_POLY && kval != TY_POLY &&
           kslot != TY_UNKNOWN && kval != TY_UNKNOWN;
  }
  /* Two ARRAYS whose ELEMENT kind differs are different C structs, and unlike
     a hash's VALUE kind the emitter does not rebuild one from the other at a
     return: rebuilding would hand back a copy, so writes through the getter
     would stop reaching the receiver's own array. The clash therefore reached
     cc, which named sp_IntArray / sp_PolyArray -- types the author has no way
     to connect back to the `Array[untyped]` they wrote (#4151). */
  if (fs == 2 && ks == 1 && kv == 1) {
    /* A POLY array is the one array kind the emitter DOES materialize into a
       typed one at a boundary (sp_StrArray_from_poly_array, #1827), so it can
       satisfy any array slot. A RETURN converts in the other direction too:
       a typed array entering a declared Array[untyped] return is rebuilt with
       its elements boxed, the same copy the unseeded compiler emits when a
       caller's use widens such a value (sp_PolyArray_from_int_array at the
       call site) -- so the wider declaration is satisfied, not contradicted
       (#4191). An IVAR store converts nothing (the slot keeps the object),
       so there only an identical kind will do. */
    if (val == TY_POLY_ARRAY || (ret && slot == TY_POLY_ARRAY)) return 0;
    return slot != val;
  }
  if (fs != 2 || !ks || !kv || ks == kv) return 0;
  return 1;
}

/* The same judgement for a seeded RETURN, which is decidable in two more
   cases than an ivar assignment. A seeded return converts NOTHING: an object
   defining #to_h or #to_str placed in a Hash or String slot is the same C
   error as one defining neither (verified), so a user object crossing into a
   container or String slot is as decidable as an Array is, and a by-value
   object -- which the shared family function leaves alone because it is
   neither a scalar nor a pointer -- is decidable too. Two OBJECTS still stay
   unjudged: a subclass in an ancestor's slot is legitimate. */
static int seed_ret_family(Compiler *c, TyKind t) {
  int f = seed_repr_family(c, t);
  if (f) return f;
  if (ty_is_object(t)) return 3;
  /* A Time or a Range is a struct the function returns by value, and no
     conversion makes it a pointer, a number or another of these: each is a
     family of its own. activesupport's Time.current, declared
     `-> TimeWithZone`, answers Time.now when no zone is set, and the sp_Time
     reached the C compiler in an sp_TimeWithZone * function. (A Rational or
     a Complex is left out: a number converts into them.) A Thread, a Fiber,
     a Random and an IO are each a runtime handle (sp_thread *, sp_Fiber *,
     sp_Random *, sp_File *) that no conversion makes another value: an Array
     returned from a `-> Thread?` function reached the C compiler. */
  switch (t) {
    case TY_TIME: return 4;
    case TY_RANGE: return 5;
    case TY_FLOAT_RANGE: return 6;
    case TY_STR_RANGE: return 7;
    case TY_THREAD: return 8;
    case TY_FIBER: return 9;
    case TY_RANDOM: return 10;
    case TY_IO: return 11;
    default: return 0;
  }
}
/* ty_name has no spelling for a user class (it answers "?"), which is exactly
   the half of the message that has to be readable here. */
/* The type as the AUTHOR would have written it in the RBS. The internal
   lattice names (int_array, poly_array) named nothing the signature contains,
   so a contradiction on a container read as being about types the author had
   no way to connect back to the `Array[untyped]` they wrote (#4151). The
   buffer is the caller's: one message prints two of these. */
static const char *seed_ty_name_into(Compiler *c, TyKind t, char *buf, size_t n) {
  if (ty_is_object(t)) {
    int cid = ty_object_class(t);
    if (cid >= 0 && cid < c->nclasses && c->classes[cid].name) return c->classes[cid].name;
  }
  if (ty_is_array(t)) {
    char eb[128];
    TyKind e = ty_array_elem(t);
    snprintf(buf, n, "Array[%s]", seed_ty_name_into(c, e, eb, sizeof eb));
    return buf;
  }
  if (ty_is_hash(t)) {
    char kb[128], vb[128];
    snprintf(buf, n, "Hash[%s, %s]",
             seed_ty_name_into(c, ty_hash_key(t), kb, sizeof kb),
             seed_ty_name_into(c, ty_hash_val(t), vb, sizeof vb));
    return buf;
  }
  switch (t) {
    case TY_INT:    return "Integer";
    case TY_FLOAT:  return "Float";
    case TY_STRING: return "String";
    case TY_SYMBOL: return "Symbol";
    case TY_BOOL:   return "bool";
    case TY_NIL:    return "nil";
    case TY_PROC:   return "Proc";
    case TY_RANGE: case TY_FLOAT_RANGE: case TY_STR_RANGE: case TY_TIME_RANGE: case TY_OBJ_RANGE: return "Range";
    case TY_TIME:   return "Time";
    case TY_THREAD: return "Thread";
    case TY_FIBER:  return "Fiber";
    case TY_RANDOM: return "Random";
    case TY_IO:     return "IO";
    case TY_POLY: case TY_UNKNOWN: return "untyped";
    default: break;
  }
  { const char *nm = ty_name(t); return nm ? nm : "?"; }
}
static int seed_ret_kind(TyKind t) {
  int k = seed_ptr_kind(t);
  return k ? k : (ty_is_object(t) ? 4 : 0);
}

/* An --rbs seed the program statically contradicts.
   A seed is trusted, so codegen narrows whatever arrives into the pinned slot
   and a wrong one reinterprets the value rather than converting it. Where both
   the seed and the value are concretely typed and one is a flat scalar while
   the other is a heap pointer, no conversion exists and none is emitted -- the
   result is a pointer read as an integer. That is decidable here, so refuse
   rather than emit it.
   Deliberately narrow. Two types in the SAME family may still disagree (a
   String slot fed a Symbol) but the emitter has coercions for many such pairs,
   and a false error breaks a build that works; the dynamic half of this is
   -DSP_RBS_CHECK, which needs no such caution because it sees the real tag. */
/* Defined in codegen_util.c: 1 under SP_COLLECT_ERRORS. Reached by name rather
   than through codegen_internal.h, which analyze does not include. */

/* One contradiction used to end the run. On a seeded tree that is the check hit
   first, and fixing one signature only buys the next one a whole compile later
   -- 115 seconds a round on a 347-signature tree (#4140). Under
   SP_COLLECT_ERRORS, report each one and keep going, then fail once at the end:
   the run still refuses to emit (a seed is trusted, so acting on a contradicted
   one is the bug this check exists to prevent), but it hands back the whole
   list. Same bargain the codegen gaps already make. */
typedef struct { int fid, ln; const char *nm; } SeedIvarReport;
/* Can the value of `v` only be false or nil (falsy), or only a value that is
   neither (not falsy)? Read off the literals, the operators and the methods
   a call reaches (each of their values); 0 when it cannot tell. The left of
   a `||` answers only when truthy and the left of a `&&` only when falsy
   (VPR_*): an operand that cannot be that never is the value. */
static int seed_value_only_rec(Compiler *c, int v, int falsy, int depth, VoMemo *memo) {
  const NodeTable *nt = c->nt;
  if (v < 0) return 0;
  VoFrame fr;
  VoProbe pr = vo_pred_enter(memo, vo_key_node_sub(v, falsy), depth, &fr);
  if (pr != VOR_EXPLORE) return pr;
  int r = 0;
  switch (nt_kind(nt, v)) {
  case NK_NilNode: case NK_FalseNode:
    r = falsy;
    break;
  case NK_TrueNode:
    r = !falsy;
    break;
  /* `a || b` is a when truthy and b when not; `a && b` is a when falsy and
     b when not */
  case NK_OrNode:
    r = falsy ? seed_value_only_rec(c, nt_ref(nt, v, "left"), 1, depth + 1, memo) &&
                seed_value_only_rec(c, nt_ref(nt, v, "right"), 1, depth + 1, memo)
              : seed_value_only_rec(c, nt_ref(nt, v, "left"), 0, depth + 1, memo) ||
                seed_value_only_rec(c, nt_ref(nt, v, "right"), 0, depth + 1, memo);
    break;
  case NK_AndNode:
    r = falsy ? seed_value_only_rec(c, nt_ref(nt, v, "right"), 1, depth + 1, memo)
              : seed_value_only_rec(c, nt_ref(nt, v, "left"), 0, depth + 1, memo) &&
                seed_value_only_rec(c, nt_ref(nt, v, "right"), 0, depth + 1, memo);
    break;
  case NK_CallNode: {
    int ms[CPT_MAX], nm = cplan_targets(c, v, ms, CPT_MAX);
    if (nm <= 0) break;
    r = 1;
    for (int i = 0; i < nm; i++) {
      VoFrame mfr;
      VoProbe mp = vo_pred_enter(memo, (VoKey){ VOK_METHOD, ms[i], falsy, NULL }, depth, &mfr);
      if (mp != VOR_EXPLORE) {
        if (!mp) { r = 0; break; }
        continue;
      }
      int vals[64];
      /* a path that answers nil adds no value to the falsy walk, and ends
         the other: it is nil */
      int n = falsy ? method_value_leaves_or_nil(c, ms[i], vals, 64) : method_value_leaves(c, ms[i], vals, 64);
      int mr = 1;
      if (n < 0 || (!falsy && n == 0)) mr = 0;
      else {
        for (int j = 0; j < n; j++)
          if (!seed_value_only_rec(c, vals[j], falsy, depth + 1, memo)) { mr = 0; break; }
      }
      if (!vo_pred_leave(memo, &mfr, mr)) { r = 0; break; }
    }
    break;
  }
  default:
    r = 0;
    break;
  }
  return vo_pred_leave(memo, &fr, r);
}

static int seed_value_only(Compiler *c, int v, int falsy) {
  VoMemo memo;
  vo_memo_init_pred(&memo, 8, /*absorb=*/1, /*capped_val=*/0, /*cycle_val=*/0);
  int r = seed_value_only_rec(c, v, falsy, 0, &memo);
  vo_memo_free(&memo);
  return r;
}
/* The method the parameter check takes call id to reach: a receiverless
   call as its own scope reaches it (a sibling class method inside a class
   method), `Mod.m` through the class's singleton methods first, a call on
   an object through its class; -1 when the target is not known here. */
static int seed_call_target(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  int mi = -1;
  if (recv < 0) mi = comp_self_call_mi(c, id, name);
  else if (nt_kind(nt, recv) == NK_ConstantReadNode) {
    int rc = const_node_class_index(c, recv);
    /* `Mod.m` is a class (singleton) method, which is not in the instance
       chain; fall back to it before giving up. */
    if (rc >= 0) mi = call_target(c, id, rc, name, CT_CMETHOD, NULL);
    if (rc >= 0 && mi < 0) mi = call_target(c, id, rc, name, 0, NULL);
  }
  else {
    TyKind rt = infer_type(c, recv);
    if (ty_is_object(rt)) mi = call_target(c, id, ty_object_class(rt), name, 0, NULL);
  }
  return mi;
}

/* seed_chase_contradicts' walk: the (method, parameter) pairs it has
   entered, the call sites it has read, and a type of the values it found,
   for the message */
typedef struct { int *seen; int nseen, cseen, sites; TyKind shown; } SeedChase;
#define SEED_CHASE_DEPTH 4
#define SEED_CHASE_SITES 64

/* May method mi be called in a way no call site names: a Symbol spelling
   its name (send, public_send, method, alias, define_method), or a super
   from a method of that name */
static int seed_chase_dynamic(Compiler *c, const char *name) {
  const NodeTable *nt = c->nt;
  NT_FOREACH_KIND(nt, NK_SymbolNode, s) {
    const char *v = nt_str(nt, s, "value");
    if (v && sp_streq(v, name)) return 1;
  }
  static const NodeKind sk[] = { NK_SuperNode, NK_ForwardingSuperNode };
  for (int q = 0; q < 2; q++)
    NT_FOREACH_KIND(nt, sk[q], s) {
      Scope *ss = comp_scope_of(c, s);
      if (ss && ss->name && sp_streq(ss->name, name)) return 1;
    }
  return 0;
}

/* Is every value that can reach node a of a type the seed `slot`
   contradicts? A concretely typed value is judged as the parameter check
   judges an argument. A boxed one is followed only while it is the read of
   a method parameter its body never writes: the values are then the
   arguments every call site of the method hands that parameter (and its
   default), each followed in turn. Anything else -- a call that cannot be
   resolved, a name a Symbol spells, a splat or keyword shape, too many
   sites or too deep a chain, a method no call reaches -- answers 0, and the
   run-time check stays the only one. */
static int seed_chase_contradicts(Compiler *c, TyKind slot, int a, int depth, SeedChase *ch) {
  const NodeTable *nt = c->nt;
  if (a < 0) return 0;
  TyKind t = infer_type(c, a);
  if (t != TY_POLY) {
    if (t == TY_UNKNOWN) return 0;
    if (slot == TY_POLY_ARRAY && (ty_is_prim_array(t))) return 0;
    if (!seed_contradicts(c, slot, t, 0)) return 0;
    if (ch->shown == TY_UNKNOWN) ch->shown = t;
    return 1;
  }
  if (depth >= SEED_CHASE_DEPTH || nt_kind(nt, a) != NK_LocalVariableReadNode) return 0;
  const char *pn = nt_str(nt, a, "name");
  Scope *m = comp_scope_of(c, a);
  if (!pn || !m || !m->name || m->def_node < 0 || m->rest_idx >= 0 || m->kwrest_idx >= 0) return 0;
  int pi = -1;
  for (int i = 0; i < m->nparams; i++)
    if (m->pnames[i] && sp_streq(m->pnames[i], pn)) { pi = i; break; }
  LocalVar *lv = pi >= 0 ? scope_local(m, pn) : NULL;
  if (!lv || lv->is_block_param) return 0;
  int mi = (int)(m - c->scopes);
  /* the parameter holds what it was handed: no write of it anywhere */
  if (comp_vsite_first(c, VS_WRITE, NK_LocalVariableReadNode, pn, lv->owner >= 0 ? lv->owner : mi) >= 0) return 0;
  for (int i = 0; i < ch->nseen; i += 2)
    if (ch->seen[i] == mi && ch->seen[i + 1] == pi) return 1;   /* (a cycle hands on nothing new) */
  if (ch->nseen + 2 > ch->cseen) {
    ch->cseen = ch->cseen ? ch->cseen * 2 : 16;
    ch->seen = sp_xrealloc(ch->seen, sizeof(int) * (size_t)ch->cseen);
  }
  ch->seen[ch->nseen++] = mi; ch->seen[ch->nseen++] = pi;
  if (seed_chase_dynamic(c, m->name)) return 0;
  int any = 0;
  int dflt = m->pdefault ? m->pdefault[pi] : -1;
  for (int id = an_calls_named_first(c, m->name); id >= 0; id = an_calls_named_next(id)) {
    if (nt_kind(nt, id) != NK_CallNode) continue;
    if (++ch->sites > SEED_CHASE_SITES) return 0;
    int tmi = seed_call_target(c, id, m->name);
    if (tmi < 0) return 0;      /* a call that may reach the method at run time */
    if (tmi != mi) continue;
    if (nt_ref(nt, id, "block") >= 0 && nt_kind(nt, nt_ref(nt, id, "block")) == NK_BlockArgumentNode) return 0;
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    if (argc > m->nparams) return 0;
    for (int k = 0; k < argc; k++) {
      NodeKind ak = nt_kind(nt, argv[k]);
      if (nt_is_nonpos_arg_kind(ak)) return 0;
    }
    int v = pi < argc ? argv[pi] : dflt;
    if (v < 0) return 0;
    if (!seed_chase_contradicts(c, slot, v, depth + 1, ch)) return 0;
    any = 1;
  }
  if (dflt >= 0 && !seed_chase_contradicts(c, slot, dflt, depth + 1, ch)) return 0;
  return any;
}

/* --strict-rbs: check whether a settled slot type `settled` still represents
   the declared RBS type `decl` (rather than having dropped/widened away). */
static int strict_rbs_slot_equiv(TyKind decl, TyKind settled) {
  if (settled == decl) return 1;
  if ((ty_is_string(decl)) &&
      (ty_is_string(settled)))
    return 1;
  if (decl == TY_INT && settled == TY_BIGINT) return 1;
  /* `Hash[untyped, untyped]` declares any Hash: its seed gives way to a Hash
     of another form (seed_form_gives_way), and the slot settles on that form
     or, where forms mix, on the box the declaration was read as before. */
  if (decl == TY_POLY_POLY_HASH && (ty_is_hash(settled) || settled == TY_POLY)) return 1;
  return 0;
}

/* True when `v` is an empty container literal (`{}`, `[]`, `Hash.new`, `Array.new`)
   that codegen builds directly at `slot`'s declared container kind. */
static int strict_rbs_is_empty_container(Compiler *c, int v, TyKind slot) {
  const NodeTable *nt = c->nt;
  v = nt_paren_single(nt, v);
  if (v < 0) return 0;
  if (nt_kind(nt, v) == NK_StatementsNode) {
    int bn = 0; const int *bb = nt_arr(nt, v, "body", &bn);
    v = (bn > 0 && bb) ? nt_paren_single(nt, bb[bn - 1]) : -1;
    if (v < 0) return 0;
  }
  NodeKind k = nt_kind(nt, v);
  if (ty_is_hash(slot) && (nt_is_hash_kind(k))) {
    int en = 0; nt_arr(nt, v, "elements", &en);
    return en == 0;
  }
  if (ty_is_array(slot) && k == NK_ArrayNode) {
    int en = 0; nt_arr(nt, v, "elements", &en);
    return en == 0;
  }
  if (k == NK_CallNode && node_is_empty_container(c, v)) {
    int rc = nt_ref(nt, v, "receiver");
    const char *rn = rc >= 0 ? nt_str(nt, rc, "name") : NULL;
    if (rn && sp_streq(rn, "Hash") && ty_is_hash(slot)) return 1;
    if (rn && sp_streq(rn, "Array") && ty_is_array(slot)) return 1;
  }
  return 0;
}

/* --strict-rbs: single representation-layer predicate answering whether a value
   of settled type `val` at `node` satisfies a slot declared as `slot`.
   `pin_dropped` is 1 when the fixpoint dropped or widened the slot away from
   `slot` (e.g., a boxed value into a container seed). */
static int strict_rbs_val_fits(Compiler *c, int node, TyKind slot, TyKind val,
                               int is_ret, int pin_dropped) {
  if (slot == TY_UNKNOWN || slot == TY_POLY || slot == TY_VOID || (is_ret && slot == TY_NIL)) return 1;
  if (ty_is_nil_void_or_unknown(val)) return 1;
  if (val == TY_POLY) return !pin_dropped;
  if (val == slot) return 1;
  if ((ty_is_string(slot)) &&
      (ty_is_string(val)))
    return 1;
  if ((slot == TY_INT && val == TY_BIGINT) || (slot == TY_BIGINT && val == TY_INT))
    return 1;
  if (ty_is_object(slot) && ty_is_object(val)) {
    int cs = ty_object_class(slot), cv = ty_object_class(val);
    if (cs < 0 || cs >= c->nclasses || cv < 0 || cv >= c->nclasses) return 1;
    if (is_descendant(c, cv, cs)) return 1;
    if (comp_class_is_module(c, &c->classes[cv])) {
      int any = 0;
      for (int k = 0; k < c->nclasses; k++) {
        if (k == cv || comp_class_is_module(c, &c->classes[k]) || !comp_mixes_in(c, k, cv, 1)) continue;
        if (!is_descendant(c, k, cs)) return 0;
        any = 1;
      }
      if (any) return 1;
    }
    return 0;
  }
  if (ty_is_object(val)) {
    int cv = ty_object_class(val);
    if (cv >= 0 && cv < c->nclasses) {
      if ((ty_is_string(slot)) && comp_ary_is_str(c, cv)) return 1;
      if (ty_is_array(slot) && comp_ary_is_array_proper(c, cv)) return 1;
      if (ty_is_hash(slot) && comp_ary_is_hash(c, cv)) return 1;
      if (slot == TY_TIME && comp_ary_is_time(c, cv)) return 1;
    }
  }
  if (slot == TY_POLY_ARRAY && (ty_is_prim_array(val) || ty_is_row_table(val)))
    return 1;
  if (slot == TY_STR_POLY_HASH && (val == TY_STR_STR_HASH || val == TY_STR_INT_HASH))
    return 1;
  if (slot == TY_POLY_POLY_HASH && ty_is_hash(val)) return 1;
  if ((slot == TY_BOOL || val == TY_BOOL) && slot != val) return 0;
  if ((slot == TY_SYMBOL || val == TY_SYMBOL) && slot != val) return 0;
  if (seed_contradicts(c, slot, val, is_ret)) return 0;
  if (repr_coerce_text_form(c, node, val, slot, CO_HOLD) == CF_REFUSE) return 0;
  return 1;
}

/* The initialize a `new` call reaches: Cls.new, self.new, or a bare new in a
   class method, when the class defines no `new` of its own. */
static int seed_new_initialize(Compiler *c, int id, const char *name) {
  if (!sp_streq(name, "new")) return -1;
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  int rc = -1;
  if (recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) {
    rc = const_node_class_index(c, recv);
    if (rc >= 0 && call_target(c, id, rc, name, CT_CMETHOD, NULL) >= 0) return -1;
  }
  else if (recv < 0 || nt_kind(nt, recv) == NK_SelfNode) {
    Scope *in = comp_scope_of(c, id);
    if (in && in->is_cmethod && in->class_id >= 0) rc = in->class_id;
  }
  return rc >= 0 ? call_target(c, id, rc, "initialize", CT_IMPLIED, NULL) : -1;
}

/* Resolve direct call targets for --strict-rbs: covers ConstantPathNode,
   Cls.new -> Cls#initialize, SelfNode, and CP_DIRECT call plans in addition
   to seed_call_target. */
static int seed_call_target_strict(Compiler *c, int id, const char *name) {
  int mi = seed_call_target(c, id, name);
  if (mi >= 0) return mi;
  const NodeTable *nt = c->nt;
  int recv = nt_ref(nt, id, "receiver");
  if (recv >= 0) {
    NodeKind rk = nt_kind(nt, recv);
    if (nt_is_const_ref_kind(rk)) {
      int rc = const_node_class_index(c, recv);
      if (rc >= 0) {
        mi = call_target(c, id, rc, name, CT_CMETHOD, NULL);
        if (mi < 0 && sp_streq(name, "new"))
          mi = call_target(c, id, rc, "initialize", 0, NULL);
        if (mi < 0) mi = call_target(c, id, rc, name, 0, NULL);
        if (mi >= 0) return mi;
      }
    }
    else if (rk == NK_SelfNode) {
      mi = comp_self_call_mi(c, id, name);
      if (mi < 0 && sp_streq(name, "new")) {
        Scope *in = comp_scope_of(c, id);
        if (in && in->is_cmethod && in->class_id >= 0)
          mi = call_target(c, id, in->class_id, "initialize", 0, NULL);
      }
      if (mi >= 0) return mi;
    }
  }
  else if (sp_streq(name, "new")) {
    Scope *in = comp_scope_of(c, id);
    if (in && in->is_cmethod && in->class_id >= 0) {
      mi = call_target(c, id, in->class_id, "initialize", 0, NULL);
      if (mi >= 0) return mi;
    }
  }
  if (!is_send_family(name) && !sp_streq(name, "method") && !sp_streq(name, "public_method") &&
      !sp_streq(name, "instance_method") && !sp_streq(name, "respond_to?")) {
    CallPlan cp = cplan_user(c, id);
    if (cp.dispatch == CP_DIRECT && cp.mi >= 0 && !cp.method_call && cp.via != UC_SEND_BLIND)
      return cp.mi;
  }
  return -1;
}

/* A computed class's new binds its arguments to every compatible
   initializer. Only a call that actually selects this class can contradict
   its seed. Direct calls remain subject to the checks below. */
static int speculative_new_widening(Compiler *c, const LocalVar *lv) {
  const NodeTable *nt = c->nt;
  int w = lv->why.node;
  if (w < 0) return 0;
  for (int id = an_calls_named_first(c, "new"); id >= 0; id = an_calls_named_next(id)) {
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || nt_is_const_ref_kind(nt_kind(nt, recv)) || nt_kind(nt, recv) == NK_SelfNode) continue;
    int argc = 0; const int *argv = nt_call_args(nt, id, &argc);
    for (int a = 0; a < argc; a++)
      if (argv[a] == w) return seed_call_target_strict(c, id, "new") < 0;
  }
  return 0;
}

typedef struct { int cid; const char *nm; } StrictIvarMark;

static void strict_ivar_mark_add(StrictIvarMark **marks, int *nmarks, int cid, const char *nm) {
  for (int i = 0; i < *nmarks; i++)
    if ((*marks)[i].cid == cid && sp_streq((*marks)[i].nm, nm)) return;
  *marks = sp_xrealloc(*marks, sizeof **marks * (size_t)(*nmarks + 1));
  (*marks)[(*nmarks)++] = (StrictIvarMark){ cid, nm };
}

static int strict_ivar_marked(const StrictIvarMark *marks, int nmarks, int cid, const char *nm) {
  for (int i = 0; i < nmarks; i++)
    if (marks[i].cid == cid && sp_streq(marks[i].nm, nm)) return 1;
  return 0;
}

static void strict_rbs_report_ivar_write(Compiler *c, int loc_node, int cid, int decl_cid,
                                         const char *nm, TyKind decl, TyKind val,
                                         SeedIvarReport **reported, int *nreported,
                                         StrictIvarMark **marks, int *nmarks) {
  const NodeTable *nt = c->nt;
  const char *file = NULL; int ln = 0;
  seed_node_loc(nt, loc_node, &file, &ln);
  int fid = loc_node >= 0 ? (int)nt_int(nt, loc_node, "node_file", 0) : 0;
  const char *by = inline_pin_at_ivar(c, decl_cid, nm);
  if (by) {
    for (int k = 0; k < *nreported; k++)
      if ((*reported)[k].fid == fid && (*reported)[k].ln == ln && sp_streq((*reported)[k].nm, nm))
        return;
    *reported = sp_xrealloc(*reported, sizeof **reported * (size_t)(*nreported + 1));
    (*reported)[(*nreported)++] = (SeedIvarReport){ fid, ln, nm };
  }
  strict_ivar_mark_add(marks, nmarks, cid, nm);
  strict_ivar_mark_add(marks, nmarks, decl_cid, nm);
  char _sn1[192], _sn2[192];
  if (by)
    fprintf(stderr,
            "spinel: %s:%d: --strict-rbs: inline RBS annotation contradicted: %s is declared %s at %s "
            "but this assigns %s\n",
            file, ln, nm, seed_ty_name_into(c, decl, _sn1, sizeof _sn1), by,
            seed_ty_name_into(c, val, _sn2, sizeof _sn2));
  else
    fprintf(stderr,
            "spinel: %s:%d: --strict-rbs: --rbs seed contradicted: %s is declared %s "
            "but this assigns %s\n",
            file, ln, nm, seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
            seed_ty_name_into(c, val, _sn2, sizeof _sn2));
  if (!collect_mode()) exit(1);
  rbs_state(c)->seed_bad = 1;
}

static void strict_rbs_check_ivars(Compiler *c) {
  const NodeTable *nt = c->nt;
  SeedIvarReport *reported = NULL; int nreported = 0;
  StrictIvarMark *marks = NULL; int nmarks = 0;
  for (int id = 0; id < nt->count; id++) {
    NodeKind nk = nt_kind(nt, id);
    if (nk == NK_InstanceVariableWriteNode || nk == NK_InstanceVariableOrWriteNode ||
        nk == NK_InstanceVariableAndWriteNode) {
      const char *nm = nt_str(nt, id, "name");
      int v = nt_ref(nt, id, "value");
      if (!nm || v < 0) continue;
      Scope *sc = comp_scope_of(c, id);
      if (sc && sc->name && !sc->reachable) continue;
      int cid = sc ? sc->class_id : -1;
      if (cid < 0) continue;
      int decl_cid = -1, boxed_iv = 0;
      /* (a write in a class method or in the class body is to the class
         object's variable) */
      TyKind decl = class_rbs_strict_ivar_type(c, cid, nm, sc->name ? sc->is_cmethod : 1, &decl_cid, &boxed_iv);
      if (ty_is_untyped(decl)) continue;
      ClassInfo *ci = &c->classes[cid];
      int iv = comp_ivar_index(ci, nm);
      if (iv < 0) continue;
      for (int d = 0; d < 32; d++) {
        NodeKind vk = nt_kind(nt, v);
        if (vk != NK_InstanceVariableWriteNode && vk != NK_LocalVariableWriteNode &&
            vk != NK_GlobalVariableWriteNode && vk != NK_ClassVariableWriteNode) break;
        int inner = nt_ref(nt, v, "value");
        if (inner < 0) break;
        v = inner;
      }
      if (strict_rbs_is_empty_container(c, v, decl)) continue;
      TyKind val = infer_type(c, v);
      int dropped = !boxed_iv && !strict_rbs_slot_equiv(decl, ci->ivar_types[iv]);
      if (!strict_rbs_val_fits(c, v, decl, val, 0, dropped))
        strict_rbs_report_ivar_write(c, id, cid, decl_cid, nm, decl, val,
                                     &reported, &nreported, &marks, &nmarks);
    }
    else if (nk == NK_CallNode) {
      if (nt_pass_flag(nt, id, NT_PF_RT_PROBE)) continue;
      const Scope *in = comp_scope_of(c, id);
      if (in && in->name && !in->reachable) continue;
      const char *nm = nt_str(nt, id, "name");
      int recv = nt_ref(nt, id, "receiver");
      if (!nm || recv < 0) continue;
      int an; const int *argv = nt_call_args(nt, id, &an);
      const char *base = NULL;
      if (an == 1 && argv && (base = setter_base(nm))) {
        const char *ivn = ivar_name_of(base);
        int cid = -1, wside = 0;   /* (wside: the writer's variable is an instance's, or the class object's) */
        TyKind rt = infer_type(c, recv);
        if (ty_is_object(rt)) {
          int tc = ty_object_class(rt);
          if (tc >= 0 && tc < c->nclasses && comp_is_writer(&c->classes[tc], base)) cid = tc;
        }
        else if (nt_is_const_ref_kind(nt_kind(nt, recv))) {
          int rc = const_node_class_index(c, recv);
          if (rc >= 0 && comp_is_sg_writer(&c->classes[rc], base)) { cid = rc; wside = 1; }
        }
        if (cid >= 0) {
          int decl_cid = -1, boxed_iv = 0;
          TyKind decl = class_rbs_strict_ivar_type(c, cid, ivn, wside, &decl_cid, &boxed_iv);
          if (!ty_is_untyped(decl) && !strict_rbs_is_empty_container(c, argv[0], decl)) {
            ClassInfo *ci = &c->classes[cid];
            int iv = comp_ivar_index(ci, ivn);
            int dropped = !boxed_iv && iv >= 0 && !strict_rbs_slot_equiv(decl, ci->ivar_types[iv]);
            TyKind val = infer_type(c, argv[0]);
            if (!strict_rbs_val_fits(c, argv[0], decl, val, 0, dropped))
              strict_rbs_report_ivar_write(c, argv[0], cid, decl_cid, ivn, decl, val,
                                           &reported, &nreported, &marks, &nmarks);
          }
        }
      }
      else if (sp_streq(nm, "new") && argv && an > 0 &&
               (nt_is_const_ref_kind(nt_kind(nt, recv)))) {
        int rc = const_node_class_index(c, recv);
        if (rc >= 0 && (c->classes[rc].is_struct || c->classes[rc].is_data)) {
          ClassInfo *cls = &c->classes[rc];
          int kwh = (an == 1 && nt_kind(nt, argv[0]) == NK_KeywordHashNode) ? argv[0] : -1;
          for (int a = 0; a < cls->nmembers; a++) {
            const char *ivn = cls->ivars[a];
            int decl_cid = -1, boxed_iv = 0;
            TyKind decl = class_rbs_strict_ivar_type(c, rc, ivn, 0, &decl_cid, &boxed_iv);
            if (ty_is_untyped(decl)) continue;
            int vnode = kwh >= 0 ? seed_kwarg_value(nt, kwh, ivn + 1) : (a < an ? argv[a] : -1);
            if (vnode < 0 || nt_kind(nt, vnode) == NK_SplatNode ||
                strict_rbs_is_empty_container(c, vnode, decl)) continue;
            int dropped = !boxed_iv && !strict_rbs_slot_equiv(decl, cls->ivar_types[a]);
            TyKind val = infer_type(c, vnode);
            if (!strict_rbs_val_fits(c, vnode, decl, val, 0, dropped))
              strict_rbs_report_ivar_write(c, vnode, rc, decl_cid, ivn, decl, val,
                                           &reported, &nreported, &marks, &nmarks);
          }
        }
      }
    }
  }
  /* Catch any RBS-pinned ivar whose pin was dropped or widened (including
     ancestor layout conflicts in inherit_members / infer_inherited_ivars). */
  for (int cid = 0; cid < c->nclasses; cid++) {
    ClassInfo *ci = &c->classes[cid];
    for (int i = 0; i < ci->n_rbs_orig_ivars; i++) {
      const char *ivn = ci->rbs_orig_ivars[i];
      TyKind decl = ci->rbs_orig_ivar_types[i];
      if (ty_is_untyped(decl)) continue;
      if (strict_ivar_marked(marks, nmarks, cid, ivn)) continue;
      int iv = comp_ivar_index(ci, ivn);
      if (iv < 0) continue;
      if (strict_rbs_slot_equiv(decl, ci->ivar_types[iv]))
        continue;
      const char *file = NULL; int ln = 0;
      seed_node_loc(nt, ci->def_node, &file, &ln);
      const char *by = inline_pin_at_ivar(c, cid, ivn);
      char _sn1[192], _sn2[192];
      int anc_cid = -1;
      TyKind anc_ty = TY_UNKNOWN;
      for (int p = ci->parent; p >= 0 && p < c->nclasses; p = c->classes[p].parent) {
        int piv = comp_ivar_index(&c->classes[p], ivn);
        if (piv >= 0 && c->classes[p].ivar_types[piv] != TY_UNKNOWN &&
            c->classes[p].ivar_types[piv] != TY_NIL &&
            !strict_rbs_slot_equiv(decl, c->classes[p].ivar_types[piv])) {
          anc_cid = p; anc_ty = c->classes[p].ivar_types[piv]; break;
        }
      }
      if (anc_cid >= 0) {
        if (by)
          fprintf(stderr,
                  "spinel: %s: --strict-rbs: ivar pin %s on %s (declared %s) dropped: "
                  "ancestor %s holds it as %s (layouts must stay cast-compatible)\n",
                  by, ivn, ci->name ? ci->name : "?",
                  seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                  c->classes[anc_cid].name ? c->classes[anc_cid].name : "?",
                  seed_ty_name_into(c, anc_ty, _sn2, sizeof _sn2));
        else
          fprintf(stderr,
                  "spinel: %s:%d: --strict-rbs: ivar pin %s on %s (declared %s) dropped: "
                  "ancestor %s holds it as %s (layouts must stay cast-compatible)\n",
                  file, ln, ivn, ci->name ? ci->name : "?",
                  seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                  c->classes[anc_cid].name ? c->classes[anc_cid].name : "?",
                  seed_ty_name_into(c, anc_ty, _sn2, sizeof _sn2));
      }
      else {
        if (by)
          fprintf(stderr,
                  "spinel: %s: --strict-rbs: ivar pin %s on %s (declared %s) widened to %s\n",
                  by, ivn, ci->name ? ci->name : "?",
                  seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                  seed_ty_name_into(c, ci->ivar_types[iv], _sn2, sizeof _sn2));
        else
          fprintf(stderr,
                  "spinel: %s:%d: --strict-rbs: ivar pin %s on %s (declared %s) widened to %s\n",
                  file, ln, ivn, ci->name ? ci->name : "?",
                  seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                  seed_ty_name_into(c, ci->ivar_types[iv], _sn2, sizeof _sn2));
      }
      if (!collect_mode()) exit(1);
      rbs_state(c)->seed_bad = 1;
    }
  }
  free(reported);
  free(marks);
}

/* Every value method scope s can answer with: the body's tail, and each
   explicit return inside it, a conditional one branch at a time. Fills up to
   64 sites with what each can reach, and in narrow the class a
   `return v if v.is_a?(K)` answers, or -1. */
static int seed_ret_sites(Compiler *c, int s, int *sites, unsigned *reach, int *narrow) {
  const NodeTable *nt = c->nt;
  int nsites = 0;
  seed_ret_branch_sites(nt, c->scopes[s].body, sites, reach, &nsites, 64);
  for (int k = 0; k < 64; k++) narrow[k] = -1;
  NT_FOREACH_KIND(nt, NK_ReturnNode, id) {
    if (nsites >= 64) break;
    if (c->nscope[id] != s || return_in_lambda(c, id)) continue;
    int rv = nt_ref(nt, id, "arguments");
    if (rv < 0) continue;
    int an = 0; const int *av = nt_arr(nt, rv, "arguments", &an);
    if (!av || an != 1) continue;
    int from = nsites;
    seed_ret_branch_sites(nt, av[0], sites, reach, &nsites, 64);
    /* (the guard's IfNode: the return is the only statement of its then-arm) */
    const int *par = comp_parent_map(c);
    int st = par[id], g = st >= 0 ? par[st] : -1, rn = -1;
    int kc = g >= 0 ? isa_guard_class(c, g, &rn) : -1;
    if (kc >= 0 && rn == id)
      for (int k = from; k < nsites; k++) narrow[k] = kc;
  }
  return nsites;
}
static void strict_rbs_check_returns(Compiler *c) {
  const NodeTable *nt = c->nt;
  char _sn1[192], _sn2[192];
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    int boxed_ret = ty_is_untyped(sc->ret_rbs_type) && !ty_is_untyped(sc->ret_rbs_parsed_type);
    TyKind decl = boxed_ret ? sc->ret_rbs_parsed_type : sc->ret_rbs_type;
    if (ty_is_untyped(decl) ||
        sc->body < 0 || !sc->reachable)
      continue;
    if (sc->class_id >= 0 && sc->name) {
      int eff = call_target(c, -1, sc->class_id, sc->name, sc->is_cmethod ? CT_CMETHOD : 0, NULL);
      if (eff >= 0 && eff != s) continue;
    }
    int dropped = !boxed_ret && !strict_rbs_slot_equiv(decl, sc->ret);
    int sites[64], narrow[64]; unsigned reach[64];
    int nsites = seed_ret_sites(c, s, sites, reach, narrow);
    int reported_scope = 0, nonempty_sites = 0;
    const char *cn = (sc->class_id >= 0 && sc->class_id < c->nclasses)
                       ? c->classes[sc->class_id].name : NULL;
    const char *sep = cn ? (sc->is_cmethod ? "." : "#") : "";
    const char *by = inline_pin_at_method(c, sc, -1);
    for (int k = 0; k < nsites; k++) {
      if (reach[k] == (VPR_TRUTHY | VPR_FALSY)) continue;
      if (reach[k] == VPR_FALSY && (infer_type(c, sites[k]) != TY_BOOL || seed_value_only(c, sites[k], 0))) continue;
      if (reach[k] == VPR_TRUTHY && seed_value_only(c, sites[k], 1)) continue;
      { int lit = sites[k];
        if (nt_kind(nt, lit) == NK_StatementsNode) {
          int bn2 = 0; const int *bb2 = nt_arr(nt, lit, "body", &bn2);
          lit = (bn2 > 0 && bb2) ? bb2[bn2 - 1] : -1;
        }
        if (lit >= 0 && strict_rbs_is_empty_container(c, lit, decl)) {
          NodeKind sk = nt_kind(nt, lit);
          if (sc->ret_rbs_seeded && lit < c->node_cap &&
              ((ty_is_hash(decl) && (nt_is_hash_kind(sk))) ||
               (ty_is_array(decl) && sk == NK_ArrayNode))) {
            comp_set_ntype(c, lit, decl);
            if (c->hash_want && ty_is_hash(decl)) comp_set_hash_want(c, lit, decl);
          }
          continue;
        }
      }
      nonempty_sites++;
      TyKind val = narrow[k] >= 0 ? ty_object(narrow[k]) : infer_type(c, sites[k]);
      if (strict_rbs_val_fits(c, sites[k], decl, val, 1, dropped)) continue;
      const char *file = NULL; int ln = 0;
      seed_node_loc(nt, sites[k], &file, &ln);
      char pos[1200];
      if (ln > 0) snprintf(pos, sizeof pos, "%s:%d: ", file, ln);
      else        snprintf(pos, sizeof pos, "%s: ", file);
      if (by)
        fprintf(stderr,
                "spinel: %s--strict-rbs: inline RBS annotation contradicted: %s%s%s is declared to return "
                "%s at %s but this returns %s\n",
                pos, cn ? cn : "", sep, sc->name ? sc->name : "?",
                seed_ty_name_into(c, decl, _sn1, sizeof _sn1), by,
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      else
        fprintf(stderr,
                "spinel: %s--strict-rbs: --rbs seed contradicted: %s%s%s is declared to return "
                "%s but this returns %s\n",
                pos, cn ? cn : "", sep, sc->name ? sc->name : "?",
                seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      reported_scope = 1;
      if (!collect_mode()) exit(1);
      rbs_state(c)->seed_bad = 1;
    }
    int only_empty_container = nsites > 0 && nonempty_sites == 0 &&
                               ((ty_is_array(decl) && ty_is_array(sc->ret)) ||
                                (ty_is_hash(decl) && ty_is_hash(sc->ret)));
    if (dropped && !reported_scope && !only_empty_container) {
      const char *file = NULL; int ln = 0;
      seed_node_loc(nt, sc->def_node, &file, &ln);
      fprintf(stderr,
              "spinel: %s:%d: --strict-rbs: return pin of %s%s%s (declared %s) widened to %s\n",
              file, ln, cn ? cn : "", sep, sc->name ? sc->name : "?",
              seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
              seed_ty_name_into(c, sc->ret, _sn2, sizeof _sn2));
      if (!collect_mode()) exit(1);
      rbs_state(c)->seed_bad = 1;
    }
  }
}

/* Check new(*[a, b], k: v) just as new(a, b, k: v), even if another,
   speculative new widened the initializer. Keep the call's other arguments
   in place and leave a splat of unknown length to the ordinary layout. */
static const int *strict_new_args(const NodeTable *nt, const int *argv, int *argc, int **scratch) {
  int n = 0;
  size_t cap = 0;
  for (int i = 0; i < *argc; i++) {
    int count = 1;
    const int *items = argv + i;
    if (nt_kind(nt, argv[i]) == NK_SplatNode) {
      int ary = nt_paren_single(nt, nt_ref(nt, argv[i], "expression"));
      if (ary < 0 || nt_kind(nt, ary) != NK_ArrayNode || nt_array_has_splat(nt, ary)) return argv;
      items = nt_arr(nt, ary, "elements", &count);
    }
    if (!count) continue;
    if ((size_t)n + count > cap) {
      cap = 2 * ((size_t)n + count);
      *scratch = sp_xrealloc(*scratch, sizeof **scratch * cap);
    }
    memcpy(*scratch + n, items, sizeof **scratch * (size_t)count);
    n += count;
  }
  *argc = n;
  return n ? *scratch : NULL;
}

static void strict_rbs_check_calls(Compiler *c) {
  int *expanded = NULL;
  const NodeTable *nt = c->nt;
  char _sn1[192], _sn2[192];
  unsigned char *param_reported = sp_xcalloc((size_t)(c->nscopes > 0 ? c->nscopes : 1) * 64, 1);
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    if (nt_pass_flag(nt, id, NT_PF_RT_PROBE)) continue;
    const char *name = nt_str(nt, id, "name");
    if (!name) continue;
    const Scope *in = comp_scope_of(c, id);
    if (in && in->name && !in->reachable) continue;
    /* A version-entry wrapper whose parameters were bound by a polymorphic
       dispatch call forwards that call's speculative argument into each
       version; codegen raises TypeError at run time if the arm is ever taken. */
    if (in && in->entry != ENTRY_NONE && in->cand_bound) continue;
    int mi = seed_call_target_strict(c, id, name);
    if (mi < 0 || mi >= c->nscopes) continue;
    Scope *m = &c->scopes[mi];
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    if (argv && sp_streq(name, "new") && nt_argv_has_splat(nt, argv, argc))
      argv = strict_new_args(nt, argv, &argc, &expanded);
    if (!argv || (argc > m->nparams && m->rest_idx < 0 && m->kwrest_idx < 0)) continue;
    ArgLayout L;
    call_layout(c, m, argv, argc, &L);
    for (int i = 0; i < m->nparams; i++) {
      if (i == m->rest_idx || i == m->kwrest_idx) continue;
      int a = layout_plain_arg(c, m, argv, &L, i);
      if (a < 0 && L.from[i] == ARG_BY_NAME && L.kw.role == KWH_KEYWORDS && L.kw.kwh >= 0 &&
          !L.kw.spread && m->pnames[i] && callee_param_is_declared_kwarg(c, m, m->pnames[i]))
        a = seed_kwarg_value(nt, L.kw.kwh, m->pnames[i]);
      if (a < 0 || nt_kind(nt, a) == NK_BlockArgumentNode || nt_kind(nt, a) == NK_SplatNode) continue;
      LocalVar *lv = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
      if (!lv) continue;
      int boxed_slot = ty_is_untyped(lv->rbs_decl_type) && !ty_is_untyped(lv->rbs_parsed_type);
      TyKind decl = boxed_slot ? lv->rbs_parsed_type : lv->rbs_decl_type;
      if (ty_is_untyped(decl)) continue;
      if (strict_rbs_is_empty_container(c, a, decl)) continue;
      int dropped = !boxed_slot && !strict_rbs_slot_equiv(decl, lv->type);
      TyKind val = infer_type(c, a);
      int via_mi = -1, via_pi = -1;
      if (val == TY_POLY && !dropped) {
        SeedChase ch = { NULL, 0, 0, 0, TY_UNKNOWN };
        int all = seed_chase_contradicts(c, decl, a, 0, &ch);
        if (all && ch.nseen >= 2) { via_mi = ch.seen[0]; via_pi = ch.seen[1]; }
        free(ch.seen);
        if (!all || ch.shown == TY_UNKNOWN) continue;
        val = ch.shown;
      }
      if (strict_rbs_val_fits(c, a, decl, val, 0, dropped)) continue;
      /* Runtime-name send arm (`send(name, h)`): keep the runtime TypeError
         behavior for unrelated arms (#6672). */
      if (nt_int(nt, id, "dyn_arm", 0) && nt_str(nt, id, "dyn_name")) {
        const char *vc = builtin_class_of_type(val);
        if (!vc) vc = seed_ty_name_into(c, val, _sn2, sizeof _sn2);
        char msg[512];
        snprintf(msg, sizeof msg, "%s: parameter %s is declared %s by --rbs but got %s",
                 name, m->pnames[i], seed_ty_name_into(c, decl, _sn1, sizeof _sn1), vc);
        nt_node_set_str((NodeTable *)nt, id, "seed_type_error", msg);
        break;
      }
      if (param_reported && i < 64) param_reported[mi * 64 + i] = 1;
      const char *file = NULL; int ln = 0;
      seed_node_loc(nt, a, &file, &ln);
      const char *by = inline_pin_at_method(c, m, i);
      if (by)
        fprintf(stderr,
                "spinel: %s:%d: --strict-rbs: inline RBS annotation contradicted: parameter %s of %s is "
                "declared %s at %s but this call passes %s\n",
                file, ln, m->pnames[i], m->name ? m->name : name,
                seed_ty_name_into(c, decl, _sn1, sizeof _sn1), by,
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      else
        fprintf(stderr,
                "spinel: %s:%d: --strict-rbs: --rbs seed contradicted: parameter %s of %s is "
                "declared %s but this call passes %s\n",
                file, ln, m->pnames[i], m->name ? m->name : name,
                seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      if (via_mi >= 0)
        fprintf(stderr, "  The value is parameter %s of %s, which every call of %s hands a %s.\n",
                c->scopes[via_mi].pnames[via_pi], c->scopes[via_mi].name, c->scopes[via_mi].name,
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      if (!collect_mode()) exit(1);
      rbs_state(c)->seed_bad = 1;
    }
    arg_layout_free(&L);
  }
  /* Check parameter defaults and any parameter whose RBS pin was dropped or
     widened through a path no direct call site already reported. */
  for (int mi = 0; mi < c->nscopes; mi++) {
    Scope *m = &c->scopes[mi];
    if (!m->reachable) continue;
    const char *cn = (m->class_id >= 0 && m->class_id < c->nclasses)
                       ? c->classes[m->class_id].name : NULL;
    const char *sep = cn ? (m->is_cmethod ? "." : "#") : "";
    for (int i = 0; i < m->nparams; i++) {
      if (i == m->rest_idx || i == m->kwrest_idx || !m->pnames[i]) continue;
      LocalVar *lv = scope_local(m, m->pnames[i]);
      if (!lv) continue;
      int boxed_slot = ty_is_untyped(lv->rbs_decl_type) && !ty_is_untyped(lv->rbs_parsed_type);
      TyKind decl = boxed_slot ? lv->rbs_parsed_type : lv->rbs_decl_type;
      if (ty_is_untyped(decl)) continue;
      int dropped = !boxed_slot && !strict_rbs_slot_equiv(decl, lv->type);
      int dv = m->pdefault ? m->pdefault[i] : -1;
      if (dv >= 0 && !strict_rbs_is_empty_container(c, dv, decl)) {
        TyKind dval = infer_type(c, dv);
        if (!strict_rbs_val_fits(c, dv, decl, dval, 0, dropped)) {
          if (param_reported && i < 64) param_reported[mi * 64 + i] = 1;
          const char *file = NULL; int ln = 0;
          seed_node_loc(nt, dv, &file, &ln);
          fprintf(stderr,
                  "spinel: %s:%d: --strict-rbs: parameter %s of %s%s%s is declared %s "
                  "but its default is %s\n",
                  file, ln, m->pnames[i], cn ? cn : "", sep, m->name ? m->name : "?",
                  seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                  seed_ty_name_into(c, dval, _sn2, sizeof _sn2));
          if (!collect_mode()) exit(1);
          rbs_state(c)->seed_bad = 1;
        }
      }
      if (dropped && !(param_reported && i < 64 && param_reported[mi * 64 + i]) &&
          !(m->name && sp_streq(m->name, "initialize") && !m->is_cmethod && speculative_new_widening(c, lv))) {
        const char *file = NULL; int ln = 0;
        seed_node_loc(nt, m->def_node, &file, &ln);
        fprintf(stderr,
                "spinel: %s:%d: --strict-rbs: parameter %s of %s%s%s (declared %s) widened to %s\n",
                file, ln, m->pnames[i], cn ? cn : "", sep, m->name ? m->name : "?",
                seed_ty_name_into(c, decl, _sn1, sizeof _sn1),
                seed_ty_name_into(c, lv->type, _sn2, sizeof _sn2));
        if (!collect_mode()) exit(1);
        rbs_state(c)->seed_bad = 1;
      }
    }
  }
  free(expanded);
  free(param_reported);
}

static void check_strict_rbs_contradictions(Compiler *c) {
  strict_rbs_check_ivars(c);
  strict_rbs_check_returns(c);
  strict_rbs_check_calls(c);
  if (c->rbs && c->rbs->seed_bad) exit(1);
}
/* Does a version that entry e runs, other than method mi, take a value of type val as its parameter i? e hands every
   version what its calls pass, and only one runs: in `class Lazy < Set` under an `if`, Lazy's store(Integer, ...) or,
   where the body has not run, Set's store(String, ...). What one of them takes is no contradiction of the other's
   signature, whose arm raises TypeError at run time if such a value reaches it. */
static int seed_entry_arm_takes(Compiler *c, int e, int mi, int i, TyKind val) {
  int to[VER_MAX_ARMS + 1], n = ver_entry_targets(c, e, to, NULL);
  for (int k = 0; k < n; k++) {
    if (to[k] < 0 || to[k] == mi || i >= c->scopes[to[k]].nparams) continue;
    Scope *t = &c->scopes[to[k]];
    LocalVar *lv = t->pnames[i] ? scope_local(t, t->pnames[i]) : NULL;
    if (!lv) continue;
    TyKind slot = lv->rbs_type != TY_UNKNOWN ? lv->rbs_type : lv->type;
    if (slot == TY_POLY || !seed_contradicts(c, slot, val, 0)) return 1;
  }
  return 0;
}

/* A parameter the method's signature declares (inline or --rbs) that its
   body assigns a value of a contradicting family (`s = 1` with s declared
   String): the slot keeps the declared C type, so the store would
   reinterpret the value. A compile error, as an ivar's is. */
static void check_param_reassign_contradictions(Compiler *c) {
  const NodeTable *nt = c->nt;
  char sn1[192], sn2[192];
  NT_FOREACH_KIND(nt, NK_LocalVariableWriteNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    Scope *sc = comp_scope_of(c, id);
    if (!nm || v < 0 || !sc || sc->def_node < 0) continue;
    LocalVar *lv = scope_local(sc, nm);
    if (!lv || !lv->is_param) continue;
    TyKind slot = lv->rbs_type != TY_UNKNOWN ? lv->rbs_type : lv->type;
    if (!lv->rbs_seeded) {
      if (lv->rbs_parsed_type != TY_POLY_ARRAY) continue;
      slot = lv->rbs_parsed_type;
    }
    for (int d = 0; d < 32; d++) {
      NodeKind vk = nt_kind(nt, v);
      if (vk != NK_InstanceVariableWriteNode && vk != NK_LocalVariableWriteNode &&
          vk != NK_GlobalVariableWriteNode && vk != NK_ClassVariableWriteNode) break;
      int inner = nt_ref(nt, v, "value");
      if (inner < 0) break;
      v = inner;
    }
    TyKind val = infer_type(c, v);
    /* (judged as a return is: the store converts nothing but a typed Array into the general one) */
    if (slot == TY_POLY || !seed_contradicts(c, slot, val, 1)) continue;
    const char *by = NULL;
    struct RbsState *rs = rbs_state(c);
    for (int i = 0; i < rs->n_inline_pins && !by; i++)
      if (rs->inline_pins[i].def_node == sc->def_node && rs->inline_pins[i].params) by = rs->inline_pins[i].where;
    int ln = (int)nt_int(nt, id, "node_line", 0);
    const char *file = nt_file_path(nt, (int)nt_int(nt, id, "node_file", 0));
    if (!file || !*file) file = nt->source_file;
    if (!file || !*file) file = "source.rb";
    if (by)
      fprintf(stderr,
              "spinel: %s:%d: inline RBS annotation contradicted: parameter %s is declared %s at %s "
              "but this assigns %s\n"
              "  An annotation is trusted, so the emitted code would reinterpret the value "
              "rather than convert it.\n"
              "  Fix the annotation or the assignment.\n",
              file, ln, nm, seed_ty_name_into(c, slot, sn1, sizeof sn1), by, seed_ty_name_into(c, val, sn2, sizeof sn2));
    else
      fprintf(stderr,
              "spinel: %s:%d: --rbs seed contradicted: parameter %s of %s is declared %s but this assigns %s\n"
              "  A seed is trusted, so the emitted code would reinterpret the value "
              "rather than convert it.\n"
              "  Fix the signature or the assignment.\n",
              file, ln, nm, sc->name ? sc->name : "?", seed_ty_name_into(c, slot, sn1, sizeof sn1),
              seed_ty_name_into(c, val, sn2, sizeof sn2));
    if (!collect_mode()) exit(1);
    rs->seed_bad = 1;
  }
}

/* An arm of a runtime-name send (`send(name, h)`) that selects an attr
   writer stores its argument straight into the attribute's instance
   variable: where the --rbs pin of that variable contradicts the argument,
   the arm raises TypeError when chosen, as an arm of a def whose seeded
   parameter it contradicts does (check_seed_contradictions). The arm has
   no def scope, so the parameter check never sees it. */
static void seed_dyn_writer_arm(Compiler *c, int id, const char *name) {
  const NodeTable *nt = c->nt;
  size_t ln = strlen(name);
  if (ln < 2 || ln > 200 || name[ln - 1] != '=' || !nt_int(nt, id, "dyn_arm", 0) || !nt_str(nt, id, "dyn_name")) return;
  int argc;
  const int *argv = nt_call_args(nt, id, &argc);
  if (!argv || argc != 1) return;
  int r = nt_ref(nt, id, "receiver"), cid = -1;
  if (r >= 0) {
    TyKind rt = infer_type(c, r);
    if (ty_is_object(rt)) cid = ty_object_class(rt);
  }
  else {
    const Scope *sc = comp_scope_of(c, id);
    cid = sc && !sc->is_cmethod ? sc->class_id : -1;
  }
  if (cid < 0 || cid >= c->nclasses) return;
  const char *iv = NULL;
  char base[208];
  snprintf(base, sizeof base, "%.*s", (int)(ln - 1), name);
  iv = ivar_name_of(base);
  ClassInfo *ci = &c->classes[cid];
  int ix = class_ivar_pinned(ci, iv) ? comp_ivar_index(ci, iv) : -1;
  if (ix < 0) return;
  /* (the writer as the call plan answers the arm, not the tables) */
  MethodLookup wml = { .def_class = -1 };
  if (!call_attr_target(c, id, cid, base, CT_WRITER, &wml)) return;
  TyKind slot = ci->ivar_types[ix], val = infer_type(c, argv[0]);
  if (slot == TY_POLY || ty_is_unknown_or_void(val) || !seed_contradicts(c, slot, val, 0)) return;
  char sn1[192], sn2[192], msg[512];
  const char *vc = builtin_class_of_type(val);
  if (!vc) vc = seed_ty_name_into(c, val, sn2, sizeof sn2);
  snprintf(msg, sizeof msg, "%s: %s is declared %s by --rbs but got %s",
           name, iv, seed_ty_name_into(c, slot, sn1, sizeof sn1), vc);
  nt_node_set_str((NodeTable *)nt, id, "seed_type_error", msg);
}

void check_seed_contradictions(Compiler *c) {
  check_param_reassign_contradictions(c);
  if (g_opt_strict_rbs) { check_strict_rbs_contradictions(c); return; }
  const NodeTable *nt = c->nt;
  char _sn1[192], _sn2[192];
  SeedIvarReport *reported = NULL;
  int nreported = 0;
  NT_FOREACH_KIND(nt, NK_InstanceVariableWriteNode, id) {
    const char *nm = nt_str(nt, id, "name");
    int v = nt_ref(nt, id, "value");
    if (!nm || v < 0) continue;
    Scope *sc = comp_scope_of(c, id);
    int cid = sc ? sc->class_id : -1;
    if (cid < 0) continue;
    ClassInfo *ci = &c->classes[cid];
    if (!class_ivar_pinned(ci, nm)) continue;
    int iv = comp_ivar_index(ci, nm);
    if (iv < 0) continue;
    TyKind slot = ci->ivar_types[iv];
    /* `@a = @b = nil` assigns @a the nil at the bottom of the chain, not
       @b's slot type: the write's value is what was written */
    for (int d = 0; d < 32; d++) {
      NodeKind vk = nt_kind(nt, v);
      if (vk != NK_InstanceVariableWriteNode && vk != NK_LocalVariableWriteNode &&
          vk != NK_GlobalVariableWriteNode && vk != NK_ClassVariableWriteNode) break;
      int inner = nt_ref(nt, v, "value");
      if (inner < 0) break;
      v = inner;
    }
    TyKind val = infer_type(c, v);
    if (slot == TY_STR_POLY_HASH && val == TY_STR_STR_HASH) continue;
    /* a typed Array nothing else holds (`Array.new(2, 0.0)`) is stored as
       the general Array it is converted into, as an inferred one is: the
       copy is the only Array there is */
    if (slot == TY_POLY_ARRAY && ty_is_prim_array(val) && is_fresh_array(c, v)) continue;
    if (!seed_contradicts(c, slot, val, 0)) continue;
    int ln  = (int)nt_int(nt, id, "node_line", 0);
    int fid = (int)nt_int(nt, id, "node_file", 0);
    const char *file = nt_file_path(nt, fid);
    if (!file || !*file) file = nt->source_file;
    if (!file || !*file) file = "source.rb";
    const char *by = inline_pin_at_ivar(c, cid, nm);
    /* A write in a mixed-in module's method is cloned into each includer's
       copy, and the clone carries the annotation, so one assignment in the
       source can contradict the pin twice: it is reported once. */
    if (by) {
      int seen = 0;
      for (int k = 0; k < nreported && !seen; k++)
        seen = reported[k].fid == fid && reported[k].ln == ln && sp_streq(reported[k].nm, nm);
      if (seen) continue;
      reported = sp_xrealloc(reported, sizeof *reported * (size_t)(nreported + 1));
      reported[nreported++] = (SeedIvarReport){ fid, ln, nm };
    }
    if (by)
      fprintf(stderr,
              "spinel: %s:%d: inline RBS annotation contradicted: %s is declared %s at %s "
              "but this assigns %s\n"
              "  An annotation is trusted, so the emitted code would reinterpret the value "
              "rather than convert it.\n"
              "  Fix the annotation or the assignment.\n",
              file, ln, nm, seed_ty_name_into(c, slot, _sn1, sizeof _sn1), by,
              seed_ty_name_into(c, val, _sn2, sizeof _sn2));
    else
      fprintf(stderr,
              "spinel: %s:%d: --rbs seed contradicted: %s is declared %s but this "
              "assigns %s\n"
              "  A seed is trusted, so the emitted code would reinterpret the value "
              "rather than convert it.\n"
              "  Fix the signature or the assignment.\n",
              file, ln, nm, seed_ty_name_into(c, slot, _sn1, sizeof _sn1),
              seed_ty_name_into(c, val, _sn2, sizeof _sn2));
    if (!collect_mode()) exit(1);
    rbs_state(c)->seed_bad = 1;
  }
  free(reported);
  /* The same contradiction on a RETURN. A seeded return is trusted, so the
     emitted function carries the pinned C type and the body's value is placed
     in it as-is: a String body under a `-> Hash[...]` seed returns a char* from
     a function typed sp_SymPolyHash*, which only the C compiler used to report
     -- against generated code, and in its voice rather than spinel's (#4005).
     Same judgement as the ivar rule above: decidable only where both sides are
     concretely typed and their representations cannot convert. */
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    if (!sc->ret_rbs_seeded || sc->body < 0 || !sc->reachable) continue;
    /* A definition a later `def` has REPLACED cannot be called: dispatch
       resolves to the last one, and did before this rule existed. Judging the
       replaced body refused a program spinel compiles and runs correctly
       (#4024). Only the definition the chain actually resolves to is judged. */
    if (sc->class_id >= 0 && sc->name) {
      mtab_enter(c);   /* (construction: it reads the program's own defs to number or judge them, no call asks) */
      int eff = sc->is_cmethod ? comp_cmethod_in_chain(c, sc->class_id, sc->name, NULL)
                               : comp_method_in_chain(c, sc->class_id, sc->name, NULL);
      mtab_leave(c);
      if (eff >= 0 && eff != s) continue;
    }
    TyKind slot = sc->ret;
    int sites[64], narrow[64]; unsigned reach[64];
    int nsites = seed_ret_sites(c, s, sites, reach, narrow);
    for (int k = 0; k < nsites; k++) {
      /* The left of `||` answers only when truthy and the left of `&&` only
         when falsy; a left of both is never the value. A truthy answer of
         a site that is only false or nil, and a falsy one of a site that
         is only truthy, never happens (`falsev || s`, `true && s`). Of the
         falsy answers nil fits every slot, so only a false, a Boolean,
         can contradict. */
      if (reach[k] == (VPR_TRUTHY | VPR_FALSY)) continue;
      if (reach[k] == VPR_FALSY && (infer_type(c, sites[k]) != TY_BOOL || seed_value_only(c, sites[k], 0))) continue;
      if (reach[k] == VPR_TRUTHY && seed_value_only(c, sites[k], 1)) continue;
      /* (a site that raises gives no value, cplan_diverges) */
      if (cplan_diverges(c, sites[k], -1, -1)) continue;
      /* An EMPTY container literal carries a default kind, not evidence: a
         bare `{}` reads as the String-keyed variant and so contradicted every
         Symbol-keyed seed, though it has no keys to disagree about and the
         seed is the only thing in the program that says which kind it is
         (#4025). The seed wins; there is nothing here to judge. */
      { int lit = sites[k];
        if (nt_kind(nt, lit) == NK_StatementsNode) {
          int bn2 = 0; const int *bb2 = nt_arr(nt, lit, "body", &bn2);
          lit = (bn2 > 0 && bb2) ? bb2[bn2 - 1] : -1;
        }
        if (lit >= 0) {
        NodeKind sk = nt_kind(nt, lit);
        if (sk == NK_HashNode || sk == NK_KeywordHashNode || sk == NK_ArrayNode) {
          int en = 0; nt_arr(nt, lit, "elements", &en);
          /* A RETURNED container literal is built at the declared kind -- the
             return boundary carries the seed's type and the literal has no
             identity to preserve, so there is nothing here to judge either
             (#3279). An ivar WRITE of a literal is a different matter: the
             ivar keeps the object, so its kind has to be the declared one. */
          if (en > 0 && sk == NK_ArrayNode && ty_is_array(slot)) continue;
          if (en == 0) {
            /* An EMPTY container literal carries a DEFAULT kind, not evidence:
               a bare `{}` reads as the String-keyed variant and contradicted
               every Symbol-keyed seed, though it has no keys to disagree about.
               The seed is the only thing in the program that says which kind it
               is, so the seed wins -- and the literal is built at it, or the
               emitted return would still be the default kind (#4025). */
            if (lit < c->node_cap &&
                ((ty_is_hash(slot) && (nt_is_hash_kind(sk))) ||
                 (ty_is_array(slot) && sk == NK_ArrayNode))) {
              comp_set_ntype(c, lit, slot);
              if (c->hash_want && ty_is_hash(slot)) comp_set_hash_want(c, lit, slot);
            }
            continue;
          }
        }
        }
      }
      /* `return v if v.is_a?(K)` answers a K whatever v's static type: a
         String parameter is never a user class K, and the return does not
         run for it (#3259's narrowing, judged here as there) */
      TyKind val = narrow[k] >= 0 ? ty_object(narrow[k]) : infer_type(c, sites[k]);
      if (!seed_contradicts(c, slot, val, 1)) continue;
      int ln  = (int)nt_int(nt, sites[k], "node_line", 0);
      int fid = (int)nt_int(nt, sites[k], "node_file", 0);
      const char *file = nt_file_path(nt, fid);
      if (!file || !*file) file = nt->source_file;
      if (!file || !*file) file = "source.rb";
      const char *cn = (sc->class_id >= 0 && sc->class_id < c->nclasses)
                         ? c->classes[sc->class_id].name : NULL;
      char pos[1200];
      if (ln > 0) snprintf(pos, sizeof pos, "%s:%d: ", file, ln);
      else        snprintf(pos, sizeof pos, "%s: ", file);
      const char *by = inline_pin_at_method(c, sc, -1);
      if (by)
        fprintf(stderr,
                "spinel: %sinline RBS annotation contradicted: %s%s%s is declared to return "
                "%s at %s but this returns %s\n"
                "  An annotation is trusted, so the emitted function carries the declared type "
                "and the value is placed in it rather than converted.\n"
                "  Fix the annotation or the body.\n",
                pos, cn ? cn : "", cn ? "#" : "", sc->name ? sc->name : "?",
                seed_ty_name_into(c, slot, _sn1, sizeof _sn1), by,
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      else
        fprintf(stderr,
                "spinel: %s--rbs seed contradicted: %s%s%s is declared to return "
                "%s but this returns %s\n"
                "  A seed is trusted, so the emitted function carries the declared type "
                "and the value is placed in it rather than converted.\n"
                "  Fix the signature or the body.\n",
                pos, cn ? cn : "", cn ? "#" : "", sc->name ? sc->name : "?",
                seed_ty_name_into(c, slot, _sn1, sizeof _sn1),
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      if (!collect_mode()) exit(1);
      rbs_state(c)->seed_bad = 1;
    }
  }

  /* The same contradiction one step earlier: an argument whose type is
     concretely known, handed to a parameter the seed pinned to a type in the
     other representation family. Codegen trusts the pin, so the emitted C
     reads a hash pointer as a C string rather than converting it. Only the
     plain positional shape is judged -- a rest/keyword param, a splat
     argument, or a call whose target cannot be resolved statically leaves the
     mapping in doubt, and a false error breaks a working build. */
  NT_FOREACH_KIND(nt, NK_CallNode, id) {
    /* a respond_to? probe (`recv.m(recv)`) is analysis-only and never emitted */
    if (nt_pass_flag(nt, id, NT_PF_RT_PROBE)) continue;
    const char *name = nt_str(nt, id, "name");
    if (!name) continue;
    /* not every call: one in a method codegen drops as dead is never emitted, and its arguments carry only what no caller bound */
    const Scope *in = comp_scope_of(c, id);
    if (in && in->name && !in->reachable) continue;
    /* A version-entry wrapper whose parameters were bound by a polymorphic
       dispatch call forwards that call's speculative argument into each
       version; codegen raises the signature's TypeError at run time if the
       arm is ever taken rather than refusing the build at synthetic line 0. */
    if (in && in->entry != ENTRY_NONE && in->cand_bound) continue;
    int mi = seed_call_target(c, id, name);
    /* (a `Cls.new` reaches its initialize, judged for an IO slot only) */
    int io_only = 0;
    if (mi < 0) { mi = seed_new_initialize(c, id, name); io_only = 1; }
    if (mi < 0) seed_dyn_writer_arm(c, id, name);
    if (mi < 0 || mi >= c->nscopes) continue;
    Scope *m = &c->scopes[mi];
    if (m->rest_idx >= 0 || m->kwrest_idx >= 0) continue;
    int io_class_call = !io_only && !m->is_cmethod && nt_ref(nt, id, "receiver") >= 0 &&
                        nt_is_const_ref_kind(nt_kind(nt, nt_ref(nt, id, "receiver")));
    int argc; const int *argv = nt_call_args(nt, id, &argc);
    if (!argv || argc > m->nparams) continue;
    /* each parameter against the argument the call's layout hands it */
    ArgLayout L;
    call_layout(c, m, argv, argc, &L);
    for (int i = 0; i < m->nparams; i++) {
      int a = layout_plain_arg(c, m, argv, &L, i);
      /* a keyword the call names by a literal symbol: the value its hash holds */
      if (a < 0 && L.from[i] == ARG_BY_NAME && L.kw.role == KWH_KEYWORDS && L.kw.kwh >= 0 &&
          !L.kw.spread && m->pnames[i] && callee_param_is_declared_kwarg(c, m, m->pnames[i]))
        a = seed_kwarg_value(nt, L.kw.kwh, m->pnames[i]);
      if (a < 0 || nt_kind(nt, a) == NK_BlockArgumentNode) continue;
      LocalVar *lv = m->pnames[i] ? scope_local(m, m->pnames[i]) : NULL;
      if (!lv || !lv->rbs_seeded) continue;
      /* The DECLARED type is what a seed promises. Inference may narrow the
         slot afterwards -- an `untyped` (poly) parameter whose body indexes it
         with a symbol key reads as a symbol-keyed hash -- and that narrowing is
         spinel's own guess, not a declaration to hold a call site to (#3977). */
      TyKind slot = (lv->rbs_type != TY_UNKNOWN) ? lv->rbs_type : lv->type;
      TyKind val = infer_type(c, a);
      if (slot == TY_POLY) continue;   /* `untyped` accepts anything */
      if (io_only && !(slot == TY_IO && ty_is_object(val))) continue;
      /* (`K.put` falls back to the instance method K#put, which the call
         never reaches: an object in its IO slot is not this call's) */
      if (io_class_call && slot == TY_IO && ty_is_object(val)) continue;
      /* a boxed argument read from a parameter the seed leaves untyped: the
         values its call sites hand it, followed back while they are
         parameters too. When every one is of a type the seed contradicts,
         the call is the direct call's contradiction one step removed
         (#10681); anything less certain is left to the run-time check
         (sp_rbs_need_ary). */
      int via_mi = -1, via_pi = -1;
      if (val == TY_POLY) {
        SeedChase ch = { NULL, 0, 0, 0, TY_UNKNOWN };
        int all = seed_chase_contradicts(c, slot, a, 0, &ch);
        if (all && ch.nseen >= 2) { via_mi = ch.seen[0]; via_pi = ch.seen[1]; }
        free(ch.seen);
        if (!all || ch.shown == TY_UNKNOWN) continue;
        val = ch.shown;
      }
      /* emit_arg_or_default_fill boxes these array kinds into a general
         Array parameter (#3137). This is a conversion, not a contradiction
         (#6514). Its mutation guard still refuses a copy that would lose
         stores into an array the caller holds (#4480). Do not apply this
         exception to ivar storage or to kinds without a converter. */
      if (slot == TY_POLY_ARRAY &&
          (ty_is_prim_array(val))) continue;
      if (!seed_contradicts(c, slot, val, 0)) continue;
      if (in && in->entry != ENTRY_NONE && seed_entry_arm_takes(c, (int)(in - c->scopes), mi, i, val)) continue;
      /* An arm of a runtime-name send (`send(name, h)`, `method(name).call(h)`)
         runs only when the name selects this method, and the arm set holds
         every method the program names anywhere. Judging the arm as a call
         site refused a program whose send never picks the contradicted
         method (#6672). The arm keeps its name in the dispatch but raises
         TypeError when chosen; its call is never emitted, so the seeded
         parameter is neither reinterpreted nor widened. */
      if (nt_int(nt, id, "dyn_arm", 0) && nt_str(nt, id, "dyn_name")) {
        const char *vc = builtin_class_of_type(val);
        if (!vc && ty_is_object(val)) vc = seed_ty_name_into(c, val, _sn2, sizeof _sn2);
        if (!vc) vc = seed_ty_name_into(c, val, _sn2, sizeof _sn2);
        char msg[512];
        snprintf(msg, sizeof msg, "%s: parameter %s is declared %s by --rbs but got %s",
                 name, m->pnames[i], seed_ty_name_into(c, slot, _sn1, sizeof _sn1), vc);
        nt_node_set_str((NodeTable *)nt, id, "seed_type_error", msg);
        break;
      }
      int ln  = (int)nt_int(nt, a, "node_line", 0);
      int fid = (int)nt_int(nt, a, "node_file", 0);
      const char *file = nt_file_path(nt, fid);
      if (!file || !*file) file = nt->source_file;
      if (!file || !*file) file = "source.rb";
      const char *by = inline_pin_at_method(c, m, i);
      if (by)
        fprintf(stderr,
                "spinel: %s:%d: inline RBS annotation contradicted: parameter %s of %s is "
                "declared %s at %s but this call passes %s\n"
                "  An annotation is trusted, so the emitted code would reinterpret the value "
                "rather than convert it.\n"
                "  Fix the annotation or the call.\n",
                file, ln, m->pnames[i], io_only && m->name ? m->name : name,
                seed_ty_name_into(c, slot, _sn1, sizeof _sn1), by,
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      else
        fprintf(stderr,
                "spinel: %s:%d: --rbs seed contradicted: parameter %s of %s is "
                "declared %s but this call passes %s\n"
                "  A seed is trusted, so the emitted code would reinterpret the value "
                "rather than convert it.\n"
                "  Fix the signature or the call.\n",
                file, ln, m->pnames[i], name,
                seed_ty_name_into(c, slot, _sn1, sizeof _sn1),
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      if (via_mi >= 0)
        fprintf(stderr, "  The value is parameter %s of %s, which every call of %s hands a %s.\n",
                c->scopes[via_mi].pnames[via_pi], c->scopes[via_mi].name, c->scopes[via_mi].name,
                seed_ty_name_into(c, val, _sn2, sizeof _sn2));
      if (!collect_mode()) exit(1);
      rbs_state(c)->seed_bad = 1;
    }
    arg_layout_free(&L);
  }
  /* Collect mode gathered them; the run still fails, and stops before codegen
     so nothing is emitted from a seed we just refused. */
  if (c->rbs && c->rbs->seed_bad) exit(1);
}

/* Re-assert the type an --rbs seed declared for a parameter. The seed is the
   promise the emitted code is allowed to trust, and inference narrows a slot
   from evidence that is only about ONE call site -- an `untyped` (poly)
   parameter whose body reads `value[:key]` looks like a symbol-keyed hash, and
   every other caller then had its argument reinterpreted through that layout
   (#3977). A concrete seed is already left alone by the passes that check
   rbs_seeded; this catches the ones that do not. */
int reassert_rbs_param_seeds(Compiler *c) {
  int changed = 0;
  for (int s = 0; s < c->nscopes; s++) {
    Scope *sc = &c->scopes[s];
    for (int i = 0; i < sc->nlocals; i++) {
      LocalVar *lv = &sc->locals[i];
      if (!lv->is_param || !lv->rbs_seeded) continue;
      if (lv->rbs_type == TY_UNKNOWN || lv->type == lv->rbs_type) continue;
      /* a String Hash whose Strings it shares, boxed as their handles */
      if (lv->rbs_type == TY_STR_STR_HASH && lv->type == TY_STR_POLY_HASH) continue;
      lv_set_type(lv, lv->rbs_type);
      changed = 1;
    }
  }
  return changed;
}


int inline_rbs_has_errors(const Compiler *c) { return c->rbs ? c->rbs->inline_rbs_bad : 0; }

void check_rbs_obj_array_seeds(Compiler *c) {
  /* An --rbs `Array[Class]` ivar seed the pass could not honour is said so,
     rather than dropped without a word (#4444): the array is used in a way
     its unboxed form has no emitter for, or read from outside the class's
     own instance methods. */
  for (int ci = 0; ci < c->nclasses; ci++) {
    ClassInfo *cl = &c->classes[ci];
    for (int iv = 0; iv < cl->nivars; iv++) {
      int req = cl->ivar_oa_seed[iv];
      if (!req) continue;
      TyKind got = cl->ivar_types[iv];
      const char *asked;
      /* promote: rows of the Integers the program boxes answer the request in the boxed table */
      if (req == SEED_OA_INT_TABLE)      { if (got == TY_INT_ARRAY_ARRAY || cl->ivar_oa_conflict[iv] == 2) continue; asked = "Array[Integer]"; }
      else if (req == SEED_OA_FLT_TABLE) { if (got == TY_FLOAT_ARRAY_ARRAY) continue; asked = "Array[Float]"; }
      else if (req == SEED_OA_STR_TABLE) { if (got == TY_STR_ARRAY_ARRAY) continue; asked = "Array[String]"; }
      else {
        if (ty_is_obj_array(got)) continue;
        int want = req - 1;
        asked = want >= 0 && want < c->nclasses ? c->classes[want].name : "?";
      }
      /* A nested request can fail two ways, and they want different advice.
         The slot may have stayed boxed because a use has no emitter in the
         unboxed form, or because a row of the OTHER kind met the seed in the
         element join. The second is not a missing emitter at all but the
         signature and the code disagreeing about the element type, and it is
         the same contradiction a flat seed reports (a seed is trusted, so the
         emitted table would hand a row of one layout to a reader of the
         other): refused like one, not warned about (#4484). */
      const InlinePin *byp = inline_pin_of_ivar(c, ci, cl->ivars[iv]);
      const char *by = byp ? byp->where : NULL;
      if (req < 0 && (cl->ivar_oa_conflict[iv] == 1 || ty_is_ptr_array(got))) {
        if (by)
          fprintf(stderr,
                  "spinel: %s: inline RBS annotation contradicted: %s %s is declared Array[%s] but "
                  "the program gives it rows of another kind\n"
                  "  An annotation is trusted, so the emitted table would hand a row of one layout "
                  "to a reader of the other.\n"
                  "  Fix the annotation or the rows.\n",
                  by, cl->name, cl->ivars[iv], asked);
        else
          fprintf(stderr,
                  "spinel: --rbs seed contradicted: %s %s is declared Array[%s] but the program "
                  "gives it rows of another kind\n"
                  "  A seed is trusted, so the emitted table would hand a row of one layout to "
                  "a reader of the other.\n"
                  "  Fix the signature or the rows.\n",
                  cl->name, cl->ivars[iv], asked);
        if (!collect_mode()) exit(1);
        rbs_state(c)->seed_bad = 1;
        continue;
      }
      if (by)   /* the request is not applied, and the C is as without it */
        fprintf(stderr, "spinel: %s: warning: inline RBS: the type of %s %s is not applied: Array[%s] "
                        "stays a boxed array; every use of it must be one the unboxed array supports "
                        "([], []=, push, unshift, insert, pop, shift, delete_at, clear, delete, include?, index, count, "
                        "length, empty?, first, last, min, max, sort) from the class's own instance "
                        "methods or its attr_reader\n",
                byp->head, cl->name, cl->ivars[iv], asked);
      else
        fprintf(stderr, "warning: --rbs: %s %s: Array[%s] stays a boxed array; every use of it must be "
                        "one the unboxed array supports ([], []=, push, unshift, insert, pop, shift, delete_at, clear, "
                        "delete, include?, index, count, length, empty?, first, last, min, max, sort) "
                        "from the class's own instance methods or its attr_reader\n",
                cl->name, cl->ivars[iv], asked);
    }
  }
}

void analyze_rbs_reset(Compiler *c) {
  struct RbsState *rs = c ? c->rbs : NULL;
  if (!rs) return;
  for (int i = 0; i < rs->family_returns_n; i++) {
    free(rs->family_returns[i].ret);
    free(rs->family_returns[i].where);
    free(rs->family_returns[i].head);
  }
  free(rs->family_returns);
  for (int i = 0; i < rs->n_inline_pins; i++) {
    free(rs->inline_pins[i].ivar);
    free(rs->inline_pins[i].ret);
    free(rs->inline_pins[i].params);
  }
  free(rs->inline_pins);
  free(rs->range_end_reads);
  free(rs);
  c->rbs = NULL;
}
