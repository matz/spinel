/* responds.c -- respond_to? on a builtin value, from the public methods of
   the builtin classes of CRuby (tools/responds_gen.rb writes the table).

   A row gives the own public instance methods of a class, the own public
   methods of its singleton class, its own private instance methods, its
   superclass and its ancestors. The
   lists are sorted for strcmp. The answer is the answer of CRuby, also
   for a method that Fluxpinel lacks: a call of it then shows as a gap. */

#include "fluxpinel.h"

typedef struct {
  const char *name;
  int is_module;
  const char *super;                /* the superclass, or NULL */
  const char *const *inst;          /* the own public instance methods */
  const char *const *sing;          /* the own public singleton methods */
  const char *const *feat_inst;     /* the instance methods a feature of the runtime adds */
  const char *const *feat_sing;     /* the singleton methods a feature adds */
  const char *const *priv;          /* the own private instance methods */
  const char *const *anc;           /* the ancestors after the class */
} FxRespondRow;

/* a builtin class or module that respond_to? has no row for */
typedef struct {
  const char *name;
  const char *const *inst;          /* the own instance methods, public and private */
  const char *const *sing;          /* the own public singleton methods */
} FxOtherRow;

#include "responds.inc"

static int fx_rs_in(const char *const *list, const char *mn);

/* Whether the own list of a row has mn: the methods of a feature count
   after a require of a feature (fx_feature_loaded). */
static int fx_rs_has(const char *const *list, const char *const *feat, const char *mn) {
  return fx_rs_in(list, mn) || (fx_feature_loaded && fx_rs_in(feat, mn));
}

#define FX_RS_NROWS ((int)(sizeof fx_rs_rows / sizeof fx_rs_rows[0]))

static const FxRespondRow *fx_rs_row(const char *name) {
  int lo = 0, hi = FX_RS_NROWS - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, c = strcmp(name, fx_rs_rows[mid].name);
    if (!c) return &fx_rs_rows[mid];
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return NULL;
}

static int fx_rs_has_row(const char *name) { return fx_rs_row(name) != NULL; }

static int fx_rs_in(const char *const *list, const char *mn) {
  int n = 0;
  while (list[n]) n++;
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, c = strcmp(mn, list[mid]);
    if (!c) return 1;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return 0;
}

/* Whether the builtin class cls has the public instance method mn of its
   own, not of an ancestor. */
static int fx_rs_class_own(const char *cls, const char *mn) {
  const FxRespondRow *row = fx_rs_row(cls);
  return row && fx_rs_has(row->inst, row->feat_inst, mn);
}

/* Whether an instance of the builtin class or module cls has the private
   method mn: of cls, or of an ancestor (Random#marshal_dump, and sqrt
   for a class that includes Math). */
static int fx_rs_private(const char *cls, const char *mn) {
  const FxRespondRow *row = fx_rs_row(cls);
  if (!row) return 0;
  if (fx_rs_in(row->priv, mn)) return 1;
  for (int i = 0; row->anc[i]; i++) {
    const FxRespondRow *a = fx_rs_row(row->anc[i]);
    if (a && fx_rs_in(a->priv, mn)) return 1;
  }
  return 0;
}

/* Whether the builtin class or module cls has the private instance method
   mn of its own, not from an ancestor. */
static int fx_rs_own_private_of(const char *cls, const char *mn) {
  const FxRespondRow *row = fx_rs_row(cls);
  return row && fx_rs_in(row->priv, mn);
}

/* The own private instance methods of cls, as Symbols into a. */
static void fx_rs_private_names(sp_PolyArray *a, const char *cls) {
  const FxRespondRow *row = fx_rs_row(cls);
  for (int i = 0; row && row->priv[i]; i++) fx_names_push(a, sp_sym_intern(row->priv[i]));
}

/* The classes to which did_you_mean gives original_message before a program
   starts, and so their subclasses. The rows do not list it. */
static int fx_rs_correctable(const char *cls) {
  return !strcmp(cls, "NameError") || !strcmp(cls, "NoMethodError") || !strcmp(cls, "KeyError") ||
         !strcmp(cls, "NoMatchingPatternKeyError") || !strcmp(cls, "LoadError");
}

/* Whether an instance of the builtin class cls has the public method mn:
   of cls, or of an ancestor. */
/* Whether Complex undefines the method, one of Numeric or Comparable. */
static int fx_complex_lacks(const char *mn) {
  static const char *const no_complex[] = { "%", "<", "<=", ">", ">=", "between?", "ceil", "clamp", "div", "divmod",
    "floor", "i", "modulo", "negative?", "positive?", "remainder", "round", "step", "truncate", NULL };
  return fx_rs_in(no_complex, mn);
}

static int fx_rs_instance(const char *cls, const char *mn) {
  if (cls[0] == 'C' && !strcmp(cls, "Complex") && fx_complex_lacks(mn)) return 0;
  const FxRespondRow *row = fx_rs_row(cls);
  if (!row) return 0;
  if (!strcmp(mn, "original_message") && fx_rs_correctable(cls)) return 1;
  if (fx_rs_has(row->inst, row->feat_inst, mn)) return 1;
  for (int i = 0; row->anc[i]; i++) {
    const FxRespondRow *a = fx_rs_row(row->anc[i]);
    if (a && fx_rs_has(a->inst, a->feat_inst, mn)) return 1;
  }
  return 0;
}

/* The own public instance methods of the builtin class or module cls, as
   Symbols into a (fx_names_push); nothing for a class with no row. */
static void fx_rs_own_names(sp_PolyArray *a, const char *cls) {
  const FxRespondRow *row = fx_rs_row(cls);
  for (int i = 0; row && row->inst[i]; i++) fx_names_push(a, sp_sym_intern(row->inst[i]));
}

/* The own public singleton methods of cls (Integer.sqrt, File.open). */
static void fx_rs_singleton_names(sp_PolyArray *a, const char *cls) {
  const FxRespondRow *row = fx_rs_row(cls);
  for (int i = 0; row && row->sing[i]; i++) fx_names_push(a, sp_sym_intern(row->sing[i]));
}

/* Whether the builtin class cls has the public method mn of its own, not
   from an ancestor. */
static int fx_rs_own_of(const char *cls, const char *mn) {
  const FxRespondRow *row = fx_rs_row(cls);
  return row && fx_rs_has(row->inst, row->feat_inst, mn);
}

/* Whether the specific feature that supplies a feat_inst method of cls is loaded. */
static int fx_rs_feat_loaded(const char *cls, const char *mn) {
  if (!strcmp(cls, "IO")) return fx_console_loaded;
  if (!strcmp(cls, "Time")) {
    if (!strcmp(mn, "to_date") || !strcmp(mn, "to_datetime") || !strcmp(mn, "to_time"))
      return fx_feature_required("date");
    return fx_feature_required("time");
  }
  return fx_feature_loaded;
}

/* Like fx_rs_own_of, but gates feat_inst methods on their specific feature. */
static int fx_rs_own_bound_of(const char *cls, const char *mn) {
  const FxRespondRow *row = fx_rs_row(cls);
  return row && (fx_rs_in(row->inst, mn) || (fx_rs_feat_loaded(cls, mn) && fx_rs_in(row->feat_inst, mn)));
}

/* The class or module that owns the instance method mn of the builtin
   class cls in CRuby, by name: cls, or the first ancestor whose row has
   the method; Kernel for a private method of Kernel; cls when no row
   tells. A backtrace names a builtin method by its owner. */
static const char *fx_rs_owner(const char *cls, const char *mn) {
  const FxRespondRow *row = fx_rs_row(cls);
  if (row) {
    if (fx_rs_has(row->inst, row->feat_inst, mn)) return row->name;
    for (int i = 0; row->anc[i]; i++) {
      const FxRespondRow *a = fx_rs_row(row->anc[i]);
      if (a && fx_rs_has(a->inst, a->feat_inst, mn)) return a->name;
    }
  }
  return fx_kernel_private(mn) ? "Kernel" : cls;
}

/* The same for a method of the class itself (File.open): cls, or the
   first superclass whose row has the singleton method. */
static const char *fx_rs_sing_owner(const char *cls, const char *mn) {
  for (const FxRespondRow *row = fx_rs_row(cls); row; row = row->super ? fx_rs_row(row->super) : NULL)
    if (fx_rs_has(row->sing, row->feat_sing, mn)) return row->name;
  return cls;
}

/* Dir.scan is newer than the CRuby the tables are generated from. */
static int fx_rs_dir_scan(const char *cls, const char *mn) { return !strcmp(cls, "Dir") && !strcmp(mn, "scan"); }

/* The class of the superclass chain of cls whose singleton table has mn, or NULL when none has it. */
static const char *fx_rs_sing_owner_name(const char *cls, const char *mn) {
  if (fx_rs_dir_scan(cls, mn)) return "Dir";
  for (const FxRespondRow *row = fx_rs_row(cls); row; row = row->super ? fx_rs_row(row->super) : NULL)
    if (fx_rs_has(row->sing, row->feat_sing, mn)) return row->name;
  return NULL;
}

/* The same, for the builtin class of r. */
static int fx_rs_own(sp_RbVal r, const char *mn) {
  return fx_rs_own_of(sp_poly_class_name(r), mn);
}

/* Whether the builtin class or module cls itself has the public method mn:
   a singleton method of it or of a superclass, or a method of Class (of
   Module for a module). */
static int fx_rs_singleton(const char *cls, const char *mn) {
  if (fx_rs_dir_scan(cls, mn)) return 1;
  const FxRespondRow *row = fx_rs_row(cls);
  if (!row) return 0;
  int module = row->is_module;
  for (; row; row = row->super ? fx_rs_row(row->super) : NULL)
    if (fx_rs_has(row->sing, row->feat_sing, mn)) return 1;
  return fx_rs_instance(module ? "Module" : "Class", mn);
}

/* The nearest builtin class of c: c, or a superclass. A native class with
   a row in the table (Thread::Backtrace::Location, Binding) counts as its
   own builtin class. */
static const FxClass *fx_rs_builtin_of(const FxClass *c) {
  while (c && c->cls_id >= 0 && !(c->native && fx_rs_row(c->name))) c = c->super;
  return c;
}

/* Whether the instances of k have the public method mn as a builtin method
   of CRuby, for method_defined?: of k itself when k is builtin and not
   inherit, else of the builtin modules that k includes and of its nearest
   builtin class. -1 when the table cannot tell (k has no row). */
static int fx_rs_defined(const FxClass *k, const char *mn, int inherit) {
  /* a builtin class of the runtime has a negative id; a class of the
     kernel (0 and up) or of the walker (FX_CLS_BASE and up) has methods of
     its own, which the caller looks up first, and a builtin superclass */
  if (k->cls_id < 0 || (k->native && fx_rs_row(k->name))) {
    const FxRespondRow *row = fx_rs_row(k->name);
    if (!row) return -1;
    if (!inherit) return fx_rs_has(row->inst, row->feat_inst, mn);
    if (fx_rs_instance(k->name, mn)) return 1;
    /* the modules that the program included in the class or prepended to it */
    for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
      if (e->mod != k && e->mod->cls_id < FX_CLS_BASE && e->mod->is_module && fx_rs_instance(e->mod->name, mn)) return 1;
    return 0;
  }
  if (!inherit) return 0;
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if (e->mod->cls_id < FX_CLS_BASE && e->mod->is_module && fx_rs_instance(e->mod->name, mn)) return 1;
  const FxClass *b = fx_rs_builtin_of(k);
  if (!b) return 0;
  return fx_rs_row(b->name) ? fx_rs_instance(b->name, mn) : -1;
}

/* Whether the instances of k have the private method mn as a builtin
   method of CRuby, as fx_rs_defined does for a public one. */
static int fx_rs_private_defined(const FxClass *k, const char *mn, int inherit) {
  if (k->cls_id < 0 || (k->native && fx_rs_row(k->name))) {
    const FxRespondRow *row = fx_rs_row(k->name);
    if (!row) return 0;
    if (!inherit) return fx_rs_in(row->priv, mn);
    if (fx_rs_private(k->name, mn)) return 1;
    /* the modules that the program included in the class or prepended to it */
    for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
      if (e->mod != k && e->mod->cls_id < FX_CLS_BASE && e->mod->is_module && fx_rs_private(e->mod->name, mn)) return 1;
    return 0;
  }
  if (!inherit) return 0;
  for (const FxEntry *e = fx_anc_first(k); e; e = fx_anc_next(e))
    if (e->mod->cls_id < FX_CLS_BASE && e->mod->is_module && fx_rs_private(e->mod->name, mn)) return 1;
  const FxClass *b = fx_rs_builtin_of(k);
  return b && fx_rs_private(b->name, mn);
}

/* The builtin classes with no new, and with no allocate, as CRuby 4.0 has them (a class of Data.define has new). */
static const char *const fx_rs_no_new[] = { "Binding", "Complex", "Data", "Encoding", "Enumerator::ArithmeticSequence",
  "FalseClass", "Float", "Integer", "MatchData", "Method", "NilClass", "Process::Status", "Process::Waiter",
  "Rational", "Symbol", "Thread::Backtrace", "Thread::Backtrace::Location", "TrueClass", "UnboundMethod", NULL };
static const char *const fx_rs_no_alloc[] = { "Complex", "MatchData", "Module", "Rational", "Refinement", NULL };

/* Whether r has the public method mn as a builtin method of CRuby. A
   method of the program is not here: fx_respond_to looks it up first. */
static int fx_rs_responds(sp_RbVal r, const char *mn) {
  if (r.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(r);
    if (!k) return 0;
    /* a builtin module that the class or module extends, or a superclass
       does, as fx_find_smethod walks */
    if (k->cls_id >= FX_CLS_BASE)
      for (FxClassWalk w = { .next = k }; fx_class_walk(&w);)
        if (w.mod && fx_builtin_module_has(w.mod, sp_sym_intern(mn))) return 1;
    if (k->is_module && k->cls_id >= FX_CLS_BASE) return fx_rs_instance("Module", mn);
    const FxClass *b = fx_rs_builtin_of(k);
    const char *const *none = !b ? NULL : !strcmp(mn, "new") ? fx_rs_no_new : !strcmp(mn, "allocate") ? fx_rs_no_alloc : NULL;
    if (none && fx_rs_in(none, b->name) && (k == b || strcmp(b->name, "Data"))) return 0;
    return b ? fx_rs_singleton(b->name, mn) : fx_rs_instance("Class", mn);
  }
  const char *name = sp_poly_class_name(r);
  if (!fx_is_fx_object(r) && fx_rs_row(name)) return fx_rs_instance(name, mn);
  /* a value of a class of the program (an object, or an exception): the
     builtin modules that its class includes or the value extends, then
     the nearest builtin superclass */
  for (const FxEntry *e = fx_anc_first(fx_lookup_class(r)); e; e = fx_anc_next(e))
    if (e->mod->cls_id < FX_CLS_BASE && e->mod->is_module && fx_rs_instance(e->mod->name, mn)) return 1;
  const FxClass *b = fx_rs_builtin_of(fx_class_of(r));
  return b && fx_rs_instance(b->name, mn);
}

/* Whether the methods of the class of the exception r are known: a class of
   the program, or a builtin one with a row (or one of Errno or Encoding: fx_rs_exc_responds).
   Another builtin one, as Socket::ResolutionError, can have more of its own. */
static int fx_rs_exc_listed(sp_RbVal r) {
  const FxClass *k = fx_class_of(r);
  while (k && k->cls_id >= 0) k = k->super;
  return !k || fx_rs_has_row(k->name) || !strncmp(k->name, "Errno::", 7) || !strncmp(k->name, "Encoding::", 10);
}

/* Whether the exception r has the public method mn from a builtin class: the
   nearest one with a row (SystemCallError for Errno::ENOENT). */
static int fx_rs_exc_responds(sp_RbVal r, const char *mn) {
  /* the two of Encoding with fields have no row */
  static const char *const both[] = { "destination_encoding", "destination_encoding_name", "source_encoding",
                                      "source_encoding_name", NULL };
  static const char *const invalid[] = { "error_bytes", "incomplete_input?", "readagain_bytes", NULL };
  const int undef = fx_exc_is(r, "Encoding::UndefinedConversionError");
  if (undef || fx_exc_is(r, "Encoding::InvalidByteSequenceError")) {
    if (fx_rs_in(both, mn) || (undef ? !strcmp(mn, "error_char") : fx_rs_in(invalid, mn))) return 1;
  }
  for (const FxClass *k = fx_class_of(r); k; k = k->super)
    if (k->cls_id < 0 && fx_rs_has_row(k->name)) return fx_rs_instance(k->name, mn);
  return 0;
}

/* Whether CRuby has the class Errno::name, on any system. */
static int fx_rs_errno_name(const char *name) { return fx_rs_in(fx_rs_errno_names, name); }

/* The names of the classes of Errno, as Symbols into a (Errno.constants). */
static void fx_rs_errno_names_push(sp_PolyArray *a) {
  for (int i = 0; fx_rs_errno_names[i]; i++) fx_names_push(a, sp_sym_intern(fx_rs_errno_names[i]));
}

/* Whether the table tells that CRuby gives r no public method mn. It cannot
   tell for a class with no row, and for a value or a class that an extend
   or a singleton class can give more methods. */
static int fx_rs_lacks(sp_RbVal r, const char *mn) {
  const FxClass *b;
  if (r.tag == SP_TAG_CLASS) {
    FxClass *k = fx_class_value(r);
    if (!k || (k->meta && k->meta->chain->next)) return 0;
    b = k->is_module && k->cls_id >= FX_CLS_BASE ? NULL : fx_rs_builtin_of(k);
  } else if (fx_is_fx_object(r)) {
    b = fx_rs_builtin_of(fx_class_of(r));
  } else {
    if (!fx_rs_row(sp_poly_class_name(r))) return 0;
    b = NULL;
  }
  if ((b && !fx_rs_row(b->name)) || fx_singleton_of(r, 0)) return 0;
  return !fx_rs_responds(r, mn);
}

/* Whether CRuby can have the method mn on r: a public builtin method, a
   private method of Kernel, or any method of a value whose class has no
   row (the table cannot tell). The rows list the methods that a feature
   adds. A miss of such a method is a gap of Fluxpinel, not NoMethodError. */
static int fx_rs_known(sp_RbVal r, const char *mn) {
  if (fx_kernel_private(mn) || fx_rs_responds(r, mn)) return 1;
  if (r.tag == SP_TAG_CLASS || fx_is_fx_object(r)) {
    /* a native class with no row, or an object of one, comes from a feature */
    const FxClass *k = r.tag == SP_TAG_CLASS ? fx_class_value(r) : fx_class_of(r);
    return fx_feature_loaded && k && k->native && !k->native_sub && !fx_native_has_row(k);
  }
  return !fx_rs_row(sp_poly_class_name(r));
}

/* The names that CRuby has on a core class and the rows do not list: those
   of RubyGems, did_you_mean and error_highlight, which CRuby loads at its
   start, and those that a library of Fluxpinel adds. A super of one stops
   when a builtin class or module under Object is after the method; a super
   of one that CRuby has on every object stops whatever the receiver is. */
static const char *const fx_rs_unlisted_object_names[] = {
   "BigDecimal", "CSV", "DelegateClass", "Digest", "JSON", "URI", "callcc", "gem", "gem_original_require", "j",
   "jj", "pretty_inspect", "pretty_print", "pretty_print_cycle", "pretty_print_inspect",
   "pretty_print_instance_variables", "to_json", "to_yaml", NULL };
static const char *const fx_rs_unlisted_names[] = {
   "__send", "__send!", "_activated", "_dump", "_dump_all", "_dump_shapes", "_load", "abbrev",
   "allocation_class_path", "allocation_generation", "allocation_method_id", "allocation_sourcefile",
   "allocation_sourceline", "alphanumeric", "apply_offset", "base64", "choose", "connect_internal", "convert",
   "corrections", "count_imemo_objects", "count_nodes", "count_objects_size", "count_symbols",
   "count_tdata_objects", "current_clock_time", "dump", "dump_all", "dump_shapes", "each_prime", "encode_with",
   "expired?", "find", "force_zone!", "from_prime_division", "gen_random", "generate_snippet", "hex",
   "init_with", "internal_class_of", "internal_super_of", "ip_address?", "ip_sockets_port0", "iseuc", "isjis",
   "issjis", "isutf8", "kconv", "left", "make_time", "memsize_of", "memsize_of_all", "miller_rabin_bases",
   "miller_rabin_test", "mktmpdir", "month_days", "nonblock", "nonblock=", "nonblock?", "original_message",
   "parse_csv", "path", "pathconf", "prime?", "prime_division", "random_bytes", "random_number",
   "reachable_objects_from", "reachable_objects_from_root", "resolve_hostname", "rmtree", "second_to_timeout",
   "shellescape", "shelljoin", "shellsplit", "spell_checker", "state", "tcp_server_sockets_port0",
   "tcp_with_fast_fallback", "tcp_without_fast_fallback", "tmpdir", "to_bn", "to_csv", "to_d", "toeuc", "tojis",
   "tolocale", "tosjis", "toutf16", "toutf32", "toutf8", "trace_object_allocations",
   "trace_object_allocations_clear", "trace_object_allocations_debug_start", "trace_object_allocations_start",
   "trace_object_allocations_stop", "unix_socket_abstract_name?", "urlsafe_base64", "uuid", "uuid_v4",
   "uuid_v7", "yaml_tag", "zone_utc?", NULL };

/* Whether the row has name, with the methods of its feature, loaded or not. */
static int fx_rs_row_has(const FxRespondRow *row, const char *name) {
  return row && (fx_rs_in(row->inst, name) || fx_rs_in(row->feat_inst, name) || fx_rs_in(row->priv, name));
}

/* The same for the builtin class or module cls and its ancestors. */
static int fx_row_method(const char *cls, const char *name) {
  const FxRespondRow *row = fx_rs_row(cls);
  if (fx_rs_row_has(row, name)) return 1;
  for (int i = 0; row && row->anc[i]; i++)
    if (fx_rs_row_has(fx_rs_row(row->anc[i]), name)) return 1;
  return 0;
}

#include "no_block.h"

static int fx_no_block_has(const char *cls, int side, const char *name) {
  const char *word = sp_sprintf(" %s ", name);
  for (size_t i = 0; i < sizeof fx_no_block / sizeof *fx_no_block; i++)
    if (fx_no_block[i].side == side && !strcmp(fx_no_block[i].cls, cls)) return strstr(fx_no_block[i].names, word) != NULL;
  return 0;
}

/* Whether a method that the program defines comes ahead of the builtin one of owner: one in Object, in a module, or at
   the top level is ahead of a method of a module such as Kernel, and behind one of the class of recv. */
static int fx_program_ahead(sp_RbVal recv, const char *owner, const char *name) {
  const FxRespondRow *row = fx_rs_row(owner);
  if (row && !row->is_module && strcmp(owner, "Object") && strcmp(owner, "BasicObject")) return 0;
  return fx_find_method(fx_lookup_class(recv), sp_sym_intern(name)) != NULL;
}

/* Whether CRuby's builtin method name of recv is known not to read the block of a call: by the class or module
   that has it. */
static int fx_block_ignored(sp_RbVal recv, const char *name) {
  const FxClass *k = recv.tag == SP_TAG_CLASS ? fx_class_value(recv) : fx_class_of(recv);
  while (k && (k->singleton || !fx_rs_row(k->name))) k = k->super;
  if (!k) return 0;
  const FxRespondRow *row = fx_rs_row(k->name);
  const char *side_of = row->is_module ? "Module" : "Class";
  if (recv.tag == SP_TAG_CLASS) {
    for (const FxRespondRow *r = row; r; r = r->super ? fx_rs_row(r->super) : NULL)
      if (fx_rs_in(r->sing, name) || fx_rs_in(r->feat_sing, name)) return fx_no_block_has(r->name, 1, name);
    row = fx_rs_row(side_of);
  }
  if (fx_rs_row_has(row, name)) return !fx_program_ahead(recv, row->name, name) && fx_no_block_has(row->name, 0, name);
  for (int i = 0; row && row->anc[i]; i++)
    if (fx_rs_row_has(fx_rs_row(row->anc[i]), name))
      return !fx_program_ahead(recv, row->anc[i], name) && fx_no_block_has(row->anc[i], 0, name);
  return 0;
}

/* The same for a method of the class itself: of cls or a superclass. */
static int fx_row_own_singleton(const char *cls, const char *name) {
  for (const FxRespondRow *row = fx_rs_row(cls); row; row = row->super ? fx_rs_row(row->super) : NULL)
    if (fx_rs_in(row->sing, name) || fx_rs_in(row->feat_sing, name)) return 1;
  return 0;
}

/* Such a method, or one of Class or Module. */
static int fx_row_singleton(const char *cls, const char *name) {
  const FxRespondRow *row = fx_rs_row(cls);
  if (!row) return 0;
  return fx_row_own_singleton(cls, name) || fx_row_method(row->is_module ? "Module" : "Class", name);
}

/* A method of the class cls itself, in the row of cls (method_defined?
   with inherit false). */
static int fx_row_direct_singleton(const char *cls, const char *name) {
  const FxRespondRow *row = fx_rs_row(cls);
  return row && (fx_rs_in(row->sing, name) || fx_rs_in(row->feat_sing, name));
}

/* Whether CRuby has the method above the builtin class cls: in a superclass or a module of one. */
static int fx_builtin_above(const char *cls, const char *name) {
  static const char *const numeric[] = { "%", "<", "<=", ">", ">=", "coerce", "div", "divmod", "fdiv", "modulo", "quo",
                                         "remainder", NULL };
  const FxRespondRow *row = fx_rs_row(cls);
  if (!row || fx_kernel_private(name) || !strcmp(name, "id2name")) return 1;   /* (or a class that the table does not have) */
  for (const FxRespondRow *r = row; r; r = r->super ? fx_rs_row(r->super) : NULL) {
    if (r != row && fx_row_method(r->name, name)) return 1;
    for (int i = 0; r->anc[i]; i++)
      if (strcmp(r->anc[i], cls) && fx_row_method(r->anc[i], name)) return 1;
    if (!strcmp(r->name, "Array") || !strcmp(r->name, "Hash") || !strcmp(r->name, "Range"))
      if (!strcmp(name, "include?") || !strcmp(name, "member?")) return 1;   /* of Enumerable */
  }
  if (!strcmp(cls, "Integer") || !strcmp(cls, "Float") || !strcmp(cls, "Rational") || !strcmp(cls, "Complex"))
    for (int i = 0; numeric[i]; i++) if (!strcmp(name, numeric[i])) return 1;
  return 0;
}

/* Whether CRuby has a builtin method of name among the entries that a
   super from m searches. Such a super never reaches method_missing. */
static int fx_super_has_builtin(const FxClass *c, const FxMethod *m, const FxEntry *at, unsigned gen,
                                  const char *name) {
  if (fx_rs_in(fx_rs_unlisted_object_names, name)) return 1;
  int unlisted = fx_rs_in(fx_rs_unlisted_names, name);
  for (const FxEntry *e = fx_super_start(c, m, at, gen); e; e = fx_entry_up(e)) {
    if (e->bare) continue;
    const FxClass *k = e->mod, *of = k->attached ? k->attached : k;
    if (of->cls_id >= 0) {
      /* a class that Fluxpinel or spinel writes in Ruby can lack a method
         that the class of CRuby has. What a library adds to a core class
         (json to Object) is in fx_rs_unlisted_names. */
      /* (the Delegator of delegate has each method of CRuby's: a miss goes on to its method_missing) */
      if (e->holder->cls_id >= 0 && fx_library_class(of) && strcmp(of->name, "Delegator") &&
          strcmp(of->name, "SimpleDelegator"))
        return 1;
    } else if (k->attached ? fx_row_singleton(of->name, name) : fx_row_method(k->name, name)) return 1;
    else if (unlisted && strcmp(of->name, "Object") && strcmp(of->name, "Kernel") && strcmp(of->name, "BasicObject"))
      return 1;
  }
  /* the modules of a reopened builtin class, which may have no entry */
  const FxRespondRow *row = m->owner->cls_id < 0 && !m->owner->is_module ? fx_rs_row(m->owner->name) : NULL;
  for (int i = 0; row && row->anc[i]; i++) {
    const FxRespondRow *a = fx_rs_row(row->anc[i]);
    if (a && a->is_module && strcmp(a->name, "Kernel") && fx_row_method(a->name, name)) return 1;
  }
  return 0;
}

/* How CRuby 4.0 has the builtin method name on the builtin class or module
   k (on its class side for singleton): 2 for its own, 1 for one of a
   superclass or a module, 0 for none. The answer is the one of the table
   alone, whatever is loaded: the methods that a feature adds count too. A
   method of a module can hide one that each object has, so a module has
   those of Object. */
static int fx_rs_redefines(const FxClass *k, int singleton, const char *name) {
  const FxRespondRow *row = NULL;
  for (const FxClass *c = k; c && !row; c = c->super) {
    if (c->cls_id >= 0 && !c->native) continue;
    row = fx_rs_row(c->name);
    for (size_t i = 0; !row && i < sizeof fx_rs_others / sizeof *fx_rs_others; i++)
      if (!strcmp(fx_rs_others[i].name, c->name) && fx_rs_in(singleton ? fx_rs_others[i].sing : fx_rs_others[i].inst, name))
        return c == k ? 2 : 1;
  }
  const char *cls = row ? row->name : k->name;
  if (singleton) {
    if (!strcmp(name, "new") && fx_rs_in(fx_rs_no_new, k->name)) return 0;
    if (!strcmp(name, "allocate") && fx_rs_in(fx_rs_no_alloc, k->name)) return 0;
    if (fx_row_direct_singleton(cls, name)) return strcmp(cls, k->name) ? 1 : 2;
    return fx_row_own_singleton(cls, name) || fx_row_method(k->is_module ? "Module" : "Class", name);
  }
  if (!strcmp(cls, "Complex") && fx_complex_lacks(name)) return 0;
  if (fx_rs_row_has(row, name)) return strcmp(cls, k->name) ? 1 : 2;
  return (row && fx_row_method(cls, name)) || (k->is_module && fx_row_method("Object", name));
}
