/* codegen_ext_sub.c -- calls on an object that a host's class makes.

   A host of a program with --ext-class can make a class of its own under
   Array, Hash, String or Time. Its object is the builtin value to compiled
   code, so a call here runs the builtin method where CRuby runs the one of
   the class. The host raises there: the receiver of the call is asked first
   (ext_sub_receiver), and an argument that a thunk copies, which has no class
   after that, is asked for each name the method can call on it
   (ext_param_names). */
#include "codegen_internal.h"
#include "call_plan.h"

int enum_call_blockless_enumerator(const NodeTable *nt, int id);   /* builtin_names.c */

/* Is receiver recv a variable? It is asked ahead of the call, which can write it (`x.squeeze!`). */
int ext_sub_ahead(Compiler *c, int recv) {
  NodeKind k = nt_kind(c->nt, recv);
  return k == NK_LocalVariableReadNode || k == NK_InstanceVariableReadNode || k == NK_ClassVariableReadNode ||
         k == NK_GlobalVariableReadNode || k == NK_ConstantReadNode || k == NK_SelfNode;
}
/* What receiver recv holds, where that can be an object of a host's class: EXT_BOX a boxed value, also a local whose
   slot is boxed, read as what a test ahead found in it (`case x when String then x.size`); EXT_TEXT a String's handle,
   EXT_BYTES the bytes of a String that can be a handle's (`(f ? s : "a").size`), which lead back to it, and EXT_LIST a
   general Array or Hash, which the host's own object is, of a variable or a method of the program. An Array or a Hash
   of one kind is a copy of the host's (ext_thunk_arg). */
enum { EXT_NONE, EXT_BOX, EXT_TEXT, EXT_BYTES, EXT_LIST };
/* Can the String that expression id answers be an object it was given? A String's own methods make a new one of no
   class, with the bytes of the receiver at times (`to_s`), but for those that answer the receiver. */
static int ext_answers_given(Compiler *c, int id) {
  static const char *const self[] = { "<<", "concat", "replace", "insert", "prepend", "force_encoding", "clear", "freeze",
    "itself", "then", "yield_self", "tap", "+@", "-@", "dedup", "dup", "clone", NULL };
  static const char *const plain[] = { "to_s", "to_str", "join", NULL };
  const NodeTable *nt = c->nt;
  id = nt_paren_single(nt, id);
  NodeKind k = nt_kind(nt, id);
  if (k == NK_InterpolatedStringNode || k == NK_StringNode) return 0;
  if (k != NK_CallNode) return 1;
  int recv = nt_ref(nt, id, "receiver");
  const char *name = nt_str(nt, id, "name");
  if (cplan_user(c, id).mi >= 0 || recv < 0) return 1;
  if (!name || str_in(name, plain)) return 0;
  return repr_as_ty(c, recv) != TY_STRING || str_in(name, self) || name[strlen(name) - 1] == '!';
}
/* `x.dup`: an object of the class of x */
static const char *const ext_class_copies[] = { "dup", "clone", "-@", "dedup", NULL };
static int ext_plain_copy_call(Compiler *c, int id) {
  int n = 0;
  return id >= 0 && nt_kind(c->nt, id) == NK_CallNode && str_in(nt_str(c->nt, id, "name"), ext_class_copies) &&
         !nt_call_args(c->nt, id, &n) && nt_ref(c->nt, id, "block") < 0 && cplan_user(c, id).mi < 0;
}
static int ext_sub_kind(Compiler *c, int recv) {
  Repr r = repr_of(c, recv);
  if (r.kind == RK_BOXED) return enum_call_blockless_enumerator(c->nt, recv) ? EXT_NONE : EXT_BOX;
  if (nt_kind(c->nt, recv) == NK_LocalVariableReadNode) {
    LocalVar *lv = scope_local(comp_scope_of(c, recv), nt_str(c->nt, recv, "name"));
    if (lv && repr_of_slot(c, lv).kind == RK_BOXED) return EXT_BOX;
  }
  if (r.as_ty == TY_STRING && (!ext_sub_ahead(c, recv) || !repr_is_strbuf(r)))
    return !ext_answers_given(c, recv) ? EXT_NONE : repr_native_call_handle(c, recv) ? EXT_TEXT : EXT_BYTES;
  if (nt_kind(c->nt, recv) == NK_CallNode) {
    int copy = ext_plain_copy_call(c, recv) && ext_sub_ahead(c, nt_ref(c->nt, recv, "receiver"));
    if (cplan_user(c, recv).mi < 0 && !call_is_field_read(c, recv) && !copy) return EXT_NONE;
  }
  else if (!ext_sub_ahead(c, recv) || nt_kind(c->nt, recv) == NK_SelfNode) return EXT_NONE;
  if (r.as_ty == TY_STRING) return EXT_TEXT;
  return r.as_ty == TY_POLY_ARRAY || r.as_ty == TY_POLY_POLY_HASH ? EXT_LIST : EXT_NONE;
}
/* Is receiver recv, as it is emitted here, one to ask? */
int ext_sub_receiver_now(Compiler *c, int recv) {
  int kind = ext_sub_kind(c, recv);
  return kind == EXT_BOX ? repr_of(c, recv).kind == RK_BOXED : kind != EXT_NONE;
}
/* "method size": two names that one check asks (fx_hook_ext_sub_u) */
static const char *ext_two_names(const char *first, const char *second) {
  static SpOwnedStrList all;
  Buf b = {0};
  buf_printf(&b, "%s %s", first, second);
  sp_owned_strlist_add_copy(&all, b.p, 8);
  int i = 0;
  while (!sp_streq(all.v[i], b.p)) i++;
  free(b.p);
  return all.v[i];
}
/* A class that a host of the program makes under Array, Hash, String or Time can have its own method of a builtin
   name, which no call here reaches: the boxed receiver of a call is asked first (sp_ext_sub_recv). The receiver to ask
   for node id, with the name in *name, or -1: a call emitted with the ones it is made on (`x.each_with_index.to_a`)
   has the receiver of the nearest that is boxed. Not asked: a name no builtin class has, whose call raises for such a
   value already; one of a boxed value whose method the host's hooks run (==, <=>, to_s); a call of the compiler's own; one in a package,
   and in a builtins/ file any but `each`, as the C of CRuby calls no other; and one on the temp of a split walk, asked
   where the temp is written (ext_name). */
int ext_sub_receiver(Compiler *c, int id, const char **name) {
  static const char *const hooked[] = { "==", "===", "<=>", "to_s", "inspect", NULL };
  static const char *const compared[] = { "between?", "clamp", "!~", NULL };
  static const char *const methods[] = { "method", "public_method", NULL };
  const NodeTable *nt = c->nt;
  if (!g_ext_classes || !*g_ext_classes || id < 0) return -1;
  NodeKind k = nt_kind(nt, id);
  int call = k == NK_CallNode;
  if (!call && k != NK_IndexOrWriteNode && k != NK_IndexAndWriteNode && k != NK_IndexOperatorWriteNode) return -1;
  int builtins = ext_def_in_builtins(nt, id);
  if (an_file_in_package(nt, (int)nt_int(nt, id, "node_file", 0))) return -1;
  if (!call) {
    int recv = nt_ref(nt, id, "receiver");
    *name = "[] []=";   /* (either of the two) */
    return !builtins && recv >= 0 && ext_sub_kind(c, recv) ? recv : -1;
  }
  for (; id >= 0 && nt_kind(nt, id) == NK_CallNode; id = nt_ref(nt, id, "receiver")) {
    int recv = nt_ref(nt, id, "receiver");
    if (recv < 0 || !ext_sub_kind(c, recv)) continue;
    const char *rn = nt_kind(nt, recv) == NK_LocalVariableReadNode ? nt_str(nt, recv, "name") : NULL;
    if (rn && (strncmp(rn, "__enumrecv_", 11) == 0 || strncmp(rn, "__tosetr_", 9) == 0)) return -1;
    const char *as = nt_str(nt, id, "orig_name");
    if (!as) as = nt_str(nt, id, "written_name");
    *name = as ? as : nt_str(nt, id, "name");
    if (!*name || nt_pass_flag(nt, id, NT_PF_BUILTIN_ONLY)) return -1;
    /* (a Method object of a name is one of that method, and `method` can be the class's too: both are asked) */
    int an = 0;
    const int *av = nt_call_args(nt, id, &an);
    const char *both = NULL;
    if (str_in(*name, methods) && an == 1 && nt_kind(nt, av[0]) == NK_SymbolNode) {
      const char *of = nt_str(nt, av[0], "bam_sym");   /* (as written, where a wrapper's name stands for it) */
      if (!of) of = nt_str(nt, av[0], "value");
      if (of && (builtin_method_known_any(of) || builtin_object_method_known(of) || extend_enumerable_name_index(of) >= 0)) {
        both = ext_two_names(*name, of);
        *name = of;
      }
    }
    if (!both && ext_sub_kind(c, recv) == EXT_BOX && str_in(*name, hooked)) return -1;
    if (builtins && strcmp(*name, "each") != 0) return -1;
    if (both) { *name = both; return recv; }
    return builtin_method_known_any(*name) || builtin_object_method_known(*name) ||
           extend_enumerable_name_index(*name) >= 0 || str_in(*name, compared) ? recv : -1;
  }
  return -1;
}
/* The methods whose answer is the class's of the object, or is an object of it */
static const char *const ext_class_asks[] = { "class", "is_a?", "kind_of?", "instance_of?", "instance_variables",
  "instance_variable_get", "instance_variable_set", "instance_variable_defined?", "respond_to?", NULL };
/* A call that asks for the class of a receiver of a static type (ext_class_asks): it is emitted as one on a box, which
   the runtime answers by the object. The nodes to view as boxes, of the chain of calls from id down to recv (`x.class.to_s`,
   `x.dup.class`): 0 where id asks nothing of the kind, -1 where the receiver is no variable, which cannot be. */
int ext_sub_class_views(Compiler *c, int id, int recv, int *views) {
  const NodeTable *nt = c->nt;
  if (repr_of(c, recv).kind == RK_BOXED) return 0;
  for (; id >= 0 && id != recv && nt_kind(nt, id) == NK_CallNode; id = nt_ref(nt, id, "receiver")) {
    int on = nt_ref(nt, id, "receiver");
    if (!str_in(nt_str(nt, id, "name"), ext_class_asks)) continue;
    int copy = on != recv && ext_plain_copy_call(c, on) && nt_ref(nt, on, "receiver") == recv;
    if (on != recv && !copy) return 0;
    int from = ext_plain_copy_call(c, recv) ? nt_ref(nt, recv, "receiver") : -1;   /* (the copy itself is the receiver) */
    if (on == recv && from >= 0 && ext_sub_ahead(c, from)) {
      views[0] = from;
      views[1] = recv;
      return 2;
    }
    if (!ext_sub_ahead(c, recv)) return -1;
    views[0] = recv;
    views[1] = on;
    return copy ? 2 : 1;
  }
  return 0;
}
/* `x.dup` of a receiver of a static type: an object of a host's class is copied as one */
int emit_ext_sub_copy(Compiler *c, int id, int recv, Buf *b) {
  Repr r = repr_of(c, id);
  if (nt_ref(c->nt, id, "receiver") != recv || !ext_plain_copy_call(c, id) || !ext_sub_ahead(c, recv) ||
      repr_of(c, recv).kind == RK_BOXED || r.kind == RK_BOXED || r.as_ty != repr_as_ty(c, recv)) return 0;
  int t = ++g_tmp;
  char box[32], copy[96];
  snprintf(box, sizeof box, "_t%d", t);
  snprintf(copy, sizeof copy, "sp_ext_sub_copy(_t%d, \"%s\")", t, nt_str(c->nt, id, "name"));
  buf_printf(b, "({ sp_RbVal _t%d = ", t);
  if (nt_kind(c->nt, recv) == NK_LocalVariableReadNode) {
    int v = view_push(c, recv, TY_POLY);
    emit_expr(c, recv, b);
    view_pop(c, v);
  }
  else if (r.as_ty == TY_STRING && repr_is_strbuf(repr_of(c, recv))) {
    buf_puts(b, "sp_box_nullable_obj(");   /* (by the handle, which has the class) */
    emit_strbuf_handle_of(c, recv, b);
    buf_puts(b, ", SP_BUILTIN_STRBUF)");
  }
  else emit_boxed(c, recv, b);
  buf_printf(b, "; sp_ext_sub_p(%s) ? ", box);
  if (r.as_ty == TY_STRING) buf_printf(b, native_handle_wanted(c, id) || repr_native_call_handle(c, id) ? "sp_poly_as_strbuf(%s)" : "sp_strbuf_read(sp_poly_as_strbuf(%s))", copy);
  else emit_unbox_text(c, r.as_ty, copy, b);
  buf_puts(b, " : ");
  return 1;
}
/* Does `**h` alone hand on more of h than its pairs? Its class (a host's) or its instance variables, as CRuby's copy
   does. */
int kw_lone_on(const Compiler *c) { return ext_classes_on() || c->bivar_table; }
/* The Hash in temp dst (of type dt) has the keywords of `**h` alone, of h in temp or local src of type st: it takes the
   class of h (sp_ext_sub_kwrest) and its instance variables. One of Symbol keys alone has no class to take: the method
   that takes it is asked (emit_ext_param_check). */
static void emit_kw_lone_copy_all(Compiler *c, TyKind dt, int dst, TyKind st, const char *src, Buf *b);
void emit_kw_lone_copy(Compiler *c, TyKind dt, int dst, TyKind st, const char *src, Buf *b) {
  if (!g_cg.arm.kwc.drops || (st != TY_POLY && !ty_is_hash(st))) {
    emit_kw_lone_copy_all(c, dt, dst, st, src, b);
    return;
  }
  buf_puts(b, " if (sp_poly_length(");
  emit_boxed_text(c, st, src, b);
  buf_puts(b, ") > 0) { ");
  emit_kw_lone_copy_all(c, dt, dst, st, src, b);
  buf_puts(b, " }");
}
static void emit_kw_lone_copy_all(Compiler *c, TyKind dt, int dst, TyKind st, const char *src, Buf *b) {
  if (ext_classes_on() && dt == TY_POLY_POLY_HASH && (st == TY_POLY || st == TY_POLY_POLY_HASH))
    buf_printf(b, st == TY_POLY ? "_t%d = sp_ext_sub_kwrest(_t%d, %s);" : "_t%d = sp_ext_sub_kwrest(_t%d, sp_box_nullable_obj(%s, SP_BUILTIN_POLY_POLY_HASH));",
               dst, dst, src);
  if (!c->bivar_table || (st != TY_POLY && !ty_is_hash(st))) return;
  char dn[24];
  snprintf(dn, sizeof dn, "_t%d", dst);
  buf_puts(b, " sp_bivar_copy(");
  emit_boxed_text(c, st, src, b);
  buf_puts(b, ", ");
  emit_boxed_text(c, dt, dn, b);
  buf_puts(b, ");");
}
/* `**h` alone into the empty Hash _t<dst>, h the expression src of type st: held, since it is read more than once */
void emit_kw_lone_merge(Compiler *c, TyKind dt, int dst, TyKind st, const char *src, Buf *b) {
  int any = dt == TY_POLY_POLY_HASH, t = ++g_tmp;
  char tn[24];
  snprintf(tn, sizeof tn, "_t%d", t);
  if (st == dt) {
    emit_root_ptr(b, any ? "sp_PolyPolyHash" : "sp_SymPolyHash", t, src ? src : "NULL", " ");
    buf_printf(b, any ? "sp_PolyPolyHash_update(_t%d, _t%d); " : "sp_SymPolyHash_update(_t%d, _t%d); ", dst, t);
  }
  else {
    Buf bx = {0};
    emit_boxed_text(c, st, src ? src : "sp_box_nil()", &bx);
    emit_root_rbval(b, t, bx.p, " ");
    free(bx.p);
    buf_printf(b, any ? "sp_kw_merge_any(_t%d, _t%d); " : "sp_kwrest_merge_poly(_t%d, _t%d); ", dst, t);
    st = TY_POLY;
  }
  emit_kw_lone_copy(c, dt, dst, st, tn, b);
  buf_puts(b, " ");
}
/* `["b", s].max` of an Array literal of Strings: the elements are asked for the `<=>` that CRuby runs. Answers 0 for
   another call. */
int emit_ext_sub_literal_max(Compiler *c, int id, Buf *b) {
  static const char *const names[] = { "max", "min", NULL };
  const NodeTable *nt = c->nt;
  int recv = nt_kind(nt, id) == NK_CallNode ? nt_ref(nt, id, "receiver") : -1, n = 0;
  if (recv < 0 || nt_kind(nt, recv) != NK_ArrayNode || !str_in(nt_str(nt, id, "name"), names) || g_arm.ext_recv == recv) return 0;
  nt_call_args(nt, id, &n);
  if (n || nt_ref(nt, id, "block") >= 0 || repr_of(c, recv).kind == RK_BOXED || repr_as_ty(c, recv) != TY_STR_ARRAY) return 0;
  int t = ++g_tmp;
  Buf rb = {0};
  emit_expr(c, recv, &rb);
  buf_puts(b, "({ ");
  emit_root_ptrf(b, "sp_StrArray", t, " ", "%s", rb.p ? rb.p : "NULL");
  buf_printf(b, "sp_ext_sub_cmps(_t%d); ", t);
  free(rb.p);
  int tok = view_push_ext_recv(recv, NULL);
  ViewMark v = view_bind_typed_temp(c, recv, t, TY_STR_ARRAY);
  emit_call(c, id, b);
  view_unwind(v);
  view_pop(c, tok);
  buf_puts(b, "; })");
  return 1;
}
/* Receiver recv, asked for a method of the name (ext_sub_kind): its value, or with `ahead` the check alone, which stands
   ahead of a call that can write the variable (`x.squeeze!`) */
void emit_ext_sub_asked(Compiler *c, int recv, const char *name, int ahead, Buf *b) {
  int kind = ext_sub_kind(c, recv);
  if (kind == EXT_BOX) {
    buf_puts(b, ahead ? "(void)sp_ext_sub_recv(" : "sp_ext_sub_recv(");
    if (repr_of(c, recv).kind != RK_BOXED) emit_local_ref(c, recv, nt_str(c->nt, recv, "name"), b);
    else emit_expr(c, recv, b);
    buf_printf(b, ", \"%s\")", name);
  }
  else if (kind == EXT_BYTES) {
    buf_puts(b, ahead ? "(void)sp_ext_sub_str(" : "sp_ext_sub_str(");
    emit_expr(c, recv, b);
    buf_printf(b, ", \"%s\")", name);
  }
  else {
    int t = ++g_tmp;
    buf_printf(b, "({ __auto_type _t%d = ", t);
    if (kind == EXT_TEXT) emit_strbuf_handle_of(c, recv, b);
    else emit_expr(c, recv, b);
    buf_printf(b, "; sp_ext_sub_typed(_t%d, %s, \"%s\"); ", t,
               kind == EXT_TEXT ? "SP_BUILTIN_STRBUF" :
               repr_of(c, recv).as_ty == TY_POLY_ARRAY ? "SP_BUILTIN_POLY_ARRAY" : "SP_BUILTIN_POLY_POLY_HASH", name);
    buf_printf(b, kind == EXT_TEXT && !native_handle_wanted(c, recv) ? "sp_strbuf_read(_t%d); })" : "_t%d; })", t);
  }
  if (ahead) buf_puts(b, "; ");
}

/* ---- what a method does with a parameter that is a copy ---- */

/* the reads of each scope's locals, by scope, of the `count` nodes the program had then */
static struct { Compiler *c; const int *par; int *head, *next, count; } ext_reads;

/* What a local or a value of the walk holds of the host's object: the object itself, the thunk's copy of it, a copy
   made on the way (a call's of another kind, `dup`), or what `to_a` and `to_h` make of a copy: a plain one in CRuby
   too, so nothing that is done with it is another answer */
enum { EXT_SELF, EXT_COPY, EXT_RECOPY, EXT_PLAIN };
typedef struct { int si; const char *name; int holds; } ExtLocal;
typedef struct { int call, si, holds; } ExtCall;
typedef struct { char kind; const char *name; int cid; } ExtAsk;   /* ext_ask */
typedef struct {
  ExtLocal *v; int n, cap;
  ExtCall *calls; int ncalls, ccap;
  SpNameList names;   /* called on a copy */
  ExtAsk *asks; int nasks, acap;   /* what a copy is asked that the host tells the answer of */
  int kept;           /* bit 0: a copy goes where the host can meet it, or where this walk does not follow; bit 1: it is
                         asked for its class, or for what only the object has (ext_asks_copy) */
  unsigned answers;   /* bits of what the method itself can answer: 1 << EXT_* */
} ExtWalk;

static int ext_is_copy(TyKind t) {
  return (ty_is_array(t) && t != TY_POLY_ARRAY) || (ty_is_hash(t) && t != TY_POLY_POLY_HASH);
}
static int ext_def_param(const NodeTable *nt, const Scope *m, const char *what) {
  int ps = m->def_node >= 0 && nt_kind(nt, m->def_node) == NK_DefNode ? nt_ref(nt, m->def_node, "parameters") : -1;
  int n = 0;
  if (ps < 0) return 0;
  if (sp_streq(what, "block")) return nt_ref(nt, ps, what) >= 0;
  nt_arr(nt, ps, what, &n);
  return n;
}
static void ext_reads_build(Compiler *c) {
  const NodeTable *nt = c->nt;
  if (ext_reads.c == c && ext_reads.count == nt->count) return;
  free(ext_reads.head);
  free(ext_reads.next);
  ext_reads.c = c;
  ext_reads.count = nt->count;
  ext_reads.par = comp_parent_map(c);
  ext_reads.head = sp_xmalloc(sizeof(int) * (size_t)(c->nscopes + 1));
  ext_reads.next = sp_xmalloc(sizeof(int) * (size_t)(nt->count + 1));
  for (int s = 0; s <= c->nscopes; s++) ext_reads.head[s] = -1;
  for (int id = 0; id < nt->count; id++) {
    NodeKind k = nt_kind(nt, id);
    if (k != NK_LocalVariableReadNode && k != NK_LocalVariableOperatorWriteNode && k != NK_LocalVariableOrWriteNode &&
        k != NK_LocalVariableAndWriteNode && k != NK_ForwardingSuperNode) continue;
    Scope *sc = comp_scope_of(c, id);
    if (!sc) continue;
    int s = (int)(sc - c->scopes);
    ext_reads.next[id] = ext_reads.head[s];
    ext_reads.head[s] = id;
  }
}
static void ext_walk_local(ExtWalk *w, int si, const char *name, int holds) {
  LocalVar *lv = name ? scope_local(&ext_reads.c->scopes[si], name) : NULL;
  if (!lv) { w->kept |= holds == EXT_COPY || holds == EXT_RECOPY; return; }
  if (holds == EXT_SELF && ext_is_copy(lv->type)) holds = EXT_RECOPY;
  for (int i = 0; i < w->n; i++)
    if (w->v[i].si == si && w->v[i].holds == holds && sp_streq(w->v[i].name, name)) return;
  if (w->n == w->cap) w->v = sp_xrealloc(w->v, sizeof *w->v * (size_t)(w->cap = w->cap ? w->cap * 2 : 8));
  w->v[w->n++] = (ExtLocal){ si, name, holds };
}
/* A program method that call id surely runs, and the parameter its argument arg is: NULL where the walk cannot tell */
static const char *ext_call_param(Compiler *c, int call, int args, int arg, int *mi) {
  const NodeTable *nt = c->nt;
  int n = 0, i = 0;
  const int *av = nt_arr(nt, args, "arguments", &n);
  if (nt_kind(nt, call) != NK_CallNode) return NULL;
  CallPlan p = cplan_user(c, call);
  if (p.dispatch != CP_DIRECT || p.mi < 0) return NULL;
  const Scope *m = &c->scopes[*mi = p.mi];
  while (i < n && av[i] != arg && nt_kind(nt, av[i]) != NK_SplatNode) i++;
  if (i >= n || av[i] != arg || i >= m->nparams || (m->rest_idx >= 0 && i >= m->rest_idx) || ext_def_param(nt, m, "posts") ||
      nt_kind(nt, arg) == NK_KeywordHashNode) return NULL;
  return m->pnames[i];
}
/* Do the keywords in node kwh go to a program method that its call surely runs, *mi, and that takes keywords? */
static int ext_call_keywords(Compiler *c, int kwh, int *mi) {
  const NodeTable *nt = c->nt;
  int args = ext_reads.par[kwh], call = args >= 0 && nt_kind(nt, args) == NK_ArgumentsNode ? ext_reads.par[args] : -1;
  if (call < 0 || nt_kind(nt, call) != NK_CallNode) return 0;
  CallPlan p = cplan_user(c, call);
  if (p.dispatch != CP_DIRECT || p.mi < 0) return 0;
  const Scope *m = &c->scopes[*mi = p.mi];
  return m->kwrest_idx >= 0 ? m->pnames[m->kwrest_idx] != NULL : ext_def_param(nt, m, "keywords");
}
/* Can a program method that call id may run, one the walk does not follow, take an argument as a copy? */
static int ext_call_copies(Compiler *c, int call) {
  const char *name = nt_str(c->nt, call, "name");
  if (nt_kind(c->nt, call) != NK_CallNode || !name || cplan_user(c, call).mi < 0) return 0;
  if (sp_streq(name, "new")) name = "initialize";
  for (int s = 0; s < c->nscopes; s++) {
    if (!c->scopes[s].name || !sp_streq(c->scopes[s].name, name)) continue;
    for (int p = 0; p < c->scopes[s].nparams; p++) {
      LocalVar *lv = scope_local(&c->scopes[s], c->scopes[s].pnames[p]);
      if (lv && ext_is_copy(lv->type)) return 1;
    }
  }
  return 0;
}
/* Is the value of the block of call id thrown away, as `each` does? */
static int ext_block_dropped(Compiler *c, int call) {
  static const char *const drops[] = { "each", "each_pair", "each_key", "each_value", "each_index", "each_with_index",
    "reverse_each", "each_slice", "each_cons", "each_entry", "each_char", "each_byte", "each_line", "times", "upto",
    "downto", "step", NULL };
  return nt_kind(c->nt, call) == NK_CallNode && str_in(nt_str(c->nt, call, "name"), drops) && cplan_user(c, call).mi < 0;
}
/* Is node id in a lambda, or in a block that can run after its call, or in another thread or fiber? */
static int ext_in_kept_block(Compiler *c, int id) {
  static const char *const keeps[] = { "proc", "lambda", "new", "start", "fork", "define_method", "lazy", "trap", "at_exit",
    "define_singleton_method", "to_enum", "enum_for", "set_trace_func", "add_observer", "define_finalizer", NULL };
  const NodeTable *nt = c->nt;
  for (int up = ext_reads.par[id]; up >= 0 && nt_kind(nt, up) != NK_DefNode; up = ext_reads.par[up]) {
    if (nt_kind(nt, up) == NK_LambdaNode) return 1;
    if (nt_kind(nt, up) != NK_BlockNode) continue;
    int call = ext_reads.par[up];
    if (call < 0 || nt_kind(nt, call) != NK_CallNode || str_in(nt_str(nt, call, "name"), keeps)) return 1;
    CallPlan p = cplan_user(c, call);
    if (p.mi >= 0 && (p.dispatch != CP_DIRECT || ext_def_param(nt, &c->scopes[p.mi], "block"))) return 1;
  }
  return 0;
}
static void ext_walk_value(ExtWalk *w, int id, int holds);
/* The method that node `at` is in answers the value of node id: to the host, and to the calls the walk came by */
static void ext_walk_answer(ExtWalk *w, int id, int at, int holds) {
  Compiler *c = ext_reads.c;
  const Scope *sc = comp_scope_of(c, at);
  int si = (int)(sc - c->scopes);
  /* (a result of another kind is one more copy) */
  if (holds == EXT_COPY && sc->ret != TY_POLY && sc->ret != repr_as_ty(c, id)) holds = EXT_RECOPY;
  if (si == w->v[0].si) w->answers |= 1u << holds;
  for (int i = 0; i < w->ncalls; i++)
    if (w->calls[i].si == si && !(w->calls[i].holds & (1 << holds))) {
      w->calls[i].holds |= 1 << holds;
      ext_walk_value(w, w->calls[i].call, holds);
    }
}
/* A question of a copy that the pass asks the host too: kind '?' respond_to? of the name (NULL for any), '<' an instance of
   the module of the name or of class cid, '=' the class of the name itself, '@' the ivar of the name (NULL for any), 'k' an instance of the class that
   parameter cid of the method holds */
static void ext_ask(ExtWalk *w, char kind, const char *name, int cid) {
  for (int i = 0; i < w->nasks; i++) {
    const ExtAsk *a = &w->asks[i];
    if (a->kind == kind && a->cid == cid && (a->name == name || (a->name && name && sp_streq(a->name, name)))) return;
  }
  if (w->nasks == w->acap) w->asks = sp_xrealloc(w->asks, sizeof *w->asks * (size_t)(w->acap = w->acap ? w->acap * 2 : 8));
  w->asks[w->nasks++] = (ExtAsk){ kind, name, cid };
}
/* The place of the call's argument that holds what node id reads, where that is a parameter with no default of the method
   the thunk calls, which the method never writes; or -1 */
static int ext_given_param(ExtWalk *w, int id) {
  Compiler *c = ext_reads.c;
  const NodeTable *nt = c->nt;
  const char *name = nt_kind(nt, id) == NK_LocalVariableReadNode ? nt_str(nt, id, "name") : NULL;
  int si = w->v[0].si, n = 0;
  const Scope *sc = &c->scopes[si];
  if (!name || comp_scope_of(c, id) != sc || sc->def_node < 0 || nt_kind(nt, sc->def_node) != NK_DefNode) return -1;
  int ps = nt_ref(nt, sc->def_node, "parameters"), nw = 0;
  if (ps >= 0) nt_arr(nt, ps, "requireds", &n);
  const int *ws = nt_nodes_of_kind(nt, NK_LocalVariableWriteNode, &nw);
  for (int i = 0; i < nw; i++)
    if (comp_scope_of(c, ws[i]) == sc && sp_streq(nt_str(nt, ws[i], "name"), name)) return -1;
  for (int i = 0; i < n && i < sc->nparams; i++)
    if (sp_streq(sc->pnames[i], name)) return i;
  return -1;
}
/* A copy is asked whether it is an instance of what node id names: a class that no class of the host is under answers the
   same for the object, and a module only where the host's class does not include it */
static void ext_ask_instance(ExtWalk *w, int id) {
  static const char *const names[] = { "Array", "Hash", "Enumerable", "Object", "Kernel", "BasicObject", "String", "Symbol",
    "Integer", "Float", "Numeric", "Rational", "Complex", "NilClass", "TrueClass", "FalseClass", "Range", "Regexp", "Proc",
    "Struct", "Time", "Class", "Module", "Exception", "StandardError", "IO", "Set", NULL };
  Compiler *c = ext_reads.c;
  int k = id >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, id)) ? const_node_class_index(c, id) : -1;
  const char *name = id >= 0 && nt_kind(c->nt, id) == NK_ConstantReadNode ? nt_str(c->nt, id, "name") : NULL;
  if (k >= 0 && !class_is_builtin_or_standin(c, k)) { ext_ask(w, '<', NULL, k); return; }
  if (name && str_in(name, names)) return;
  if (name && (is_builtin_module_name(name) || is_builtin_class_name(name))) { ext_ask(w, '<', name, -1); return; }
  int given = id >= 0 ? ext_given_param(w, id) : -1;
  if (given >= 0) ext_ask(w, 'k', NULL, given);
  else w->kept |= 2;
}
/* ...and whether its class is just what node id names, which only Array and Hash can be. Answers 0 where that is not known */
static int ext_ask_exact(ExtWalk *w, int id) {
  static const char *const base[] = { "Array", "Hash", NULL };
  Compiler *c = ext_reads.c;
  if (id < 0 || !nt_is_const_ref_kind(nt_kind(c->nt, id))) return 0;
  int k = const_node_class_index(c, id);
  const char *name = nt_kind(c->nt, id) == NK_ConstantReadNode ? nt_str(c->nt, id, "name") : NULL;
  if (k >= 0 && !class_is_builtin_or_standin(c, k)) return 1;
  if (!name || !(is_builtin_module_name(name) || is_builtin_class_name(name))) return 0;
  if (str_in(name, base)) ext_ask(w, '=', name, -1);
  return 1;
}
/* Call id, `x.class`: only compared with a class that the program names? */
static int ext_class_compared(ExtWalk *w, int id) {
  static const char *const eq[] = { "==", "!=", "equal?", NULL };
  Compiler *c = ext_reads.c;
  int up = ext_reads.par[id], n = 0;
  if (up < 0 || nt_kind(c->nt, up) != NK_CallNode || nt_ref(c->nt, up, "receiver") != id || !str_in(nt_str(c->nt, up, "name"), eq)) return 0;
  const int *av = nt_call_args(c->nt, up, &n);
  return n == 1 && ext_ask_exact(w, av[0]);
}
/* Call id on a copy: can it answer otherwise than on the object? */
static void ext_asks_copy(ExtWalk *w, int id, const char *name) {
  static const char *const of_class[] = { "is_a?", "kind_of?", NULL };
  static const char *const responds[] = { "respond_to?", NULL };
  static const char *const ivars[] = { "instance_variables", NULL };
  static const char *const ivar[] = { "instance_variable_get", "instance_variable_defined?", NULL };
  static const char *const klass[] = { "class", NULL };
  static const char *const exact[] = { "instance_of?", NULL };
  Compiler *c = ext_reads.c;
  int n = 0;
  const int *av = nt_call_args(c->nt, id, &n);
  if (!str_in(name, ext_class_asks)) return;
  const char *sym = n >= 1 && nt_kind(c->nt, av[0]) == NK_SymbolNode ? nt_str(c->nt, av[0], "value") : NULL;
  if (n == 1 && str_in(name, of_class)) { ext_ask_instance(w, av[0]); return; }
  if (n >= 1 && str_in(name, responds)) {
    ext_ask(w, '?', sym, -1);
    return;
  }
  if (str_in(name, ivars) || (n == 1 && str_in(name, ivar))) { ext_ask(w, '@', sym, -1); return; }
  if (str_in(name, klass) && ext_class_compared(w, id)) return;
  if (n == 1 && str_in(name, exact) && ext_ask_exact(w, av[0])) return;
  w->kept |= 2;
}
static int ext_when_plain(NodeKind k) {
  return nt_is_simple_literal_kind(k) || k == NK_RangeNode || k == NK_RegularExpressionNode || k == NK_ArrayNode || k == NK_HashNode;
}
/* The classes that the `when`s of case id ask for */
static void ext_when_asks(ExtWalk *w, int id) {
  Compiler *c = ext_reads.c;
  int nw = 0, n = 0;
  const int *ws = nt_arr(c->nt, id, "conditions", &nw);
  for (int i = 0; i < nw; i++) {
    const int *cs = nt_arr(c->nt, ws[i], "conditions", &n);
    for (int j = 0; j < n; j++)
      if (!ext_when_plain(nt_kind(c->nt, cs[j]))) ext_ask_instance(w, cs[j]);
  }
}
/* The value of node id, which holds the host's object: what its place does with it */
static void ext_walk_value(ExtWalk *w, int id, int holds) {
  /* the methods that answer their receiver */
  static const char *const same[] = { "<<", "push", "append", "unshift", "prepend", "insert", "concat", "fill", "replace",
    "clear", "freeze", "itself", "delete_if", "keep_if", "update", "rehash", "compare_by_identity", "to_ary", "to_hash", NULL };
  static const char *const each[] = { "each", "each_pair", "each_key", "each_value", "each_index", "reverse_each",
    "each_with_index", "each_entry", "each_slice", "each_cons", NULL };
  /* ...and those that keep it, or call any name on it */
  static const char *const keeps[] = { "to_enum", "enum_for", "lazy", "method", "public_method", "extend",
    "instance_variable_set", "singleton_class", "define_singleton_method", "instance_eval", "instance_exec", "then",
    "yield_self", "tap", "send", "__send__", "public_send", "cycle", "equal?", NULL };
  /* a copy, and what is plain in CRuby too */
  static const char *const copies[] = { "dup", "clone", NULL };
  static const char *const hash_copies[] = { "merge", NULL };
  static const char *const plain[] = { "to_a", "to_h", NULL };
  static const char *const flattens[] = { "flatten", NULL };
  static const char *const prints[] = { "p", "print", NULL };
  static const char *const sends[] = { "send", "__send__", "public_send", NULL };
  static const char *const eqq[] = { "===", NULL };
  /* the ones of a builtin class that only read an argument, and puts */
  static const char *const reads[] = { "+", "-", "&", "|", "concat", "==", "!=", "<=>", "zip", "product", "difference", "union",
    "intersection", "intersect?", "merge", "merge!", "update", "replace", "puts", NULL };
  Compiler *c = ext_reads.c;
  const NodeTable *nt = c->nt;
  const int copied = holds == EXT_COPY || holds == EXT_RECOPY;
  for (int up = ext_reads.par[id]; up >= 0; id = up, up = ext_reads.par[id]) {
    int n = 0;
    /* (a receiver that the probes of its respond_to? share) */
    int probe = nt_kind(nt, up) == NK_ArgumentsNode && ext_reads.par[up] >= 0 ? ext_reads.par[up] : up;
    if (nt_pass_flag(nt, probe, NT_PF_RT_PROBE) && ext_reads.par[probe] >= 0) up = ext_reads.par[probe];
    switch (nt_kind(nt, up)) {
      case NK_StatementsNode: {
        const int *b = nt_arr(nt, up, "body", &n);
        if (n > 0 && b[n - 1] != id) return;
        continue;
      }
      case NK_ParenthesesNode: case NK_ElseNode: case NK_RescueNode: case NK_RescueModifierNode:
      case NK_AndNode: case NK_OrNode: case NK_BeginNode: case NK_MultiWriteNode:
        continue;
      case NK_EnsureNode: case NK_WhileNode: case NK_UntilNode: case NK_DefinedNode: return;
      case NK_IfNode: case NK_UnlessNode:
        if (nt_ref(nt, up, "predicate") == id) return;
        continue;
      case NK_WhenNode: {
        int in = 0;
        const int *cs = nt_arr(nt, up, "conditions", &n);
        for (int i = 0; i < n; i++) in |= cs[i] == id;
        if (in) break;
        continue;
      }
      case NK_CaseNode:
        if (nt_ref(nt, up, "predicate") == id) {
          if (copied) ext_when_asks(w, up);
          return;
        }
        continue;
      case NK_ForNode:
        if (nt_ref(nt, up, "collection") != id) return;
        if (copied) sp_namelist_add(&w->names, "each", 8);
        continue;
      case NK_BlockNode:
        if (ext_block_dropped(c, ext_reads.par[up])) return;
        break;
      case NK_EmbeddedStatementsNode:
        if (copied) sp_namelist_add(&w->names, "to_s", 8);
        return;
      case NK_SplatNode:
        if (copied && ty_is_hash(repr_as_ty(c, id))) sp_namelist_add(&w->names, "to_a", 8);
        return;
      case NK_AssocSplatNode: {   /* `{ **h }`, and `**h` with more keywords, are plain Hashes in CRuby too */
        int hash = ext_reads.par[up], mi = -1;
        if (hash < 0) break;
        nt_arr(nt, hash, "elements", &n);
        if (n > 1 || (nt_kind(nt, hash) == NK_HashNode && !nt_int(nt, hash, "kw_hash", 0))) return;
        if (nt_kind(nt, hash) != NK_KeywordHashNode || !ext_call_keywords(c, hash, &mi)) break;
        const Scope *m = &c->scopes[mi];
        if (copied && m->kwrest_idx >= 0) ext_walk_local(w, mi, m->pnames[m->kwrest_idx], EXT_RECOPY);
        return;
      }
      case NK_DefNode:
        ext_walk_answer(w, id, id, holds);
        return;
      case NK_LocalVariableWriteNode: case NK_LocalVariableOrWriteNode: case NK_LocalVariableAndWriteNode:
        ext_walk_local(w, (int)(comp_scope_of(c, up) - c->scopes), nt_str(nt, up, "name"), holds);
        continue;
      case NK_IndexOrWriteNode: case NK_IndexAndWriteNode: case NK_IndexOperatorWriteNode:
        if (nt_ref(nt, up, "receiver") != id) break;
        if (copied) { sp_namelist_add(&w->names, "[]", 8); sp_namelist_add(&w->names, "[]=", 8); }
        return;
      case NK_CallNode: {
        const char *name = nt_str(nt, up, "orig_name");
        if (!name) name = nt_str(nt, up, "written_name");
        if (!name) name = nt_str(nt, up, "name");
        const int *av = nt_call_args(nt, up, &n);
        if (name && str_in(name, sends) && n > 0 && nt_kind(nt, av[0]) == NK_SymbolNode) {   /* a call of the name it gives */
          const char *to = nt_str(nt, av[0], "value");
          if (to && !str_in(to, ext_class_asks)) name = to;
        }
        if (nt_ref(nt, up, "receiver") != id || !name || str_in(name, keeps) || cplan_user(c, up).mi >= 0) break;
        if (copied) sp_namelist_add(&w->names, name, 8);
        if (copied) ext_asks_copy(w, up, nt_str(nt, up, "name"));
        size_t len = strlen(name);
        if (str_in(name, copies) || (str_in(name, hash_copies) && ty_is_hash(repr_as_ty(c, id)))) {
          if (copied) { ext_walk_value(w, up, EXT_RECOPY); return; }
          continue;
        }
        if (str_in(name, plain)) {
          if (copied && nt_ref(nt, up, "block") < 0) ext_walk_value(w, up, EXT_PLAIN);
          return;
        }
        if (str_in(name, each)) {
          if (nt_ref(nt, up, "block") >= 0) continue;
          int on = ext_reads.par[up];   /* an Enumerator: a call on it runs now, and it is kept anywhere else */
          if (on >= 0 && nt_kind(nt, on) == NK_CallNode && nt_ref(nt, on, "receiver") == up &&
              !str_in(nt_str(nt, on, "name"), keeps) && !str_in(nt_str(nt, on, "name"), each)) return;
          break;
        }
        if (str_in(name, same) || (len > 1 && name[len - 1] == '!')) continue;
        return;
      }
      case NK_ArrayNode: {   /* (`[a, b].flatten` hands out the elements) */
        int on = ext_reads.par[up];
        if (on >= 0 && ty_is_array(repr_as_ty(c, id)) && nt_kind(nt, on) == NK_CallNode && nt_ref(nt, on, "receiver") == up &&
            str_in(nt_str(nt, on, "name"), flattens) && !nt_call_args(nt, on, &n)) return;
        break;
      }
      case NK_ArgumentsNode: {
        int call = ext_reads.par[up], mi = -1;
        if (call >= 0 && nt_kind(nt, call) == NK_ReturnNode) {
          nt_arr(nt, up, "arguments", &n);
          if (n != 1) break;
          ext_walk_answer(w, id, call, holds);
          return;
        }
        if (call < 0) break;
        const char *pn = ext_call_param(c, call, up, id, &mi);
        if (pn) {
          int seen = 0;
          for (int i = 0; i < w->ncalls; i++) seen |= w->calls[i].call == call;
          if (!seen) {
            if (w->ncalls == w->ccap)
              w->calls = sp_xrealloc(w->calls, sizeof *w->calls * (size_t)(w->ccap = w->ccap ? w->ccap * 2 : 8));
            w->calls[w->ncalls++] = (ExtCall){ call, mi, 0 };
          }
          ext_walk_local(w, mi, pn, holds);
          return;
        }
        if (holds == EXT_SELF && repr_as_ty(c, id) != TY_STRING && ext_call_copies(c, call)) w->kept |= 1;
        if (nt_kind(nt, call) != NK_CallNode || cplan_user(c, call).mi >= 0) break;
        const char *name = nt_str(nt, call, "name");
        int recv = nt_ref(nt, call, "receiver");
        if (!name) break;
        if (recv < 0 && str_in(name, prints)) {
          int print = name[1] != 0;
          if (copied) sp_namelist_add(&w->names, print ? "to_s" : "inspect", 8);
          if (print) return;
          if (nt_arr(nt, up, "arguments", &n), n == 1) { id = call; up = call; continue; }
          break;
        }
        if (str_in(name, eqq) && recv >= 0 && nt_is_const_ref_kind(nt_kind(nt, recv))) {
          if (copied) ext_ask_instance(w, recv);
          return;
        }
        if (str_in(name, reads) && (recv < 0 ? *name == 'p' && name[1] == 'u' : repr_of(c, recv).kind != RK_BOXED)) return;
        break;
      }
      default: break;
    }
    w->kept |= copied;
    return;
  }
}
/* Walks from parameter `name` of method scope si, which a thunk gives the host's object */
static ExtWalk ext_walk_param(Compiler *c, int si, const char *name) {
  ExtWalk w = {0};
  LocalVar *lv = scope_local(&c->scopes[si], name);
  if (!lv) return w;
  ext_reads_build(c);
  ext_walk_local(&w, si, name, EXT_SELF);
  if (w.n && w.v[0].holds == EXT_RECOPY) w.v[0].holds = EXT_COPY;   /* (the thunk's own) */
  for (int i = 0; i < w.n; i++) {
    ExtLocal l = w.v[i];
    int copied = l.holds == EXT_COPY || l.holds == EXT_RECOPY;
    for (int id = ext_reads.head[l.si]; id >= 0; id = ext_reads.next[id]) {
      NodeKind k = nt_kind(c->nt, id);
      if (k == NK_ForwardingSuperNode) { w.kept |= copied; continue; }
      if (!sp_streq(nt_str(c->nt, id, "name"), l.name)) continue;
      if (copied && ext_in_kept_block(c, id)) w.kept |= 1;
      if (k != NK_LocalVariableOperatorWriteNode) ext_walk_value(&w, id, l.holds);
      else if (copied) sp_namelist_add(&w.names, nt_str(c->nt, id, "binary_operator"), 8);
    }
  }
  /* only the thunk's own copy goes back as the object: one made on the way cannot, nor one that can be `to_a`'s */
  if (w.answers & (1u << EXT_RECOPY)) w.kept |= 1;
  if ((w.answers & (1u << EXT_COPY)) && (w.answers & (1u << EXT_PLAIN))) w.kept |= 1;
  free(w.v);
  free(w.calls);
  return w;
}
/* Asks the host of argument text ex of a thunk, which parameter `name` of method scope si of class ci takes, after its
   conversion to `slot`: an error where the method can call a method of the object's class on its copy, or keep the copy
   (sp_ext_sub_pass_fn). Answers whether the copy can be the method's result, which goes back as the object then
   (emit_ext_param_back): _w<p> holds what it was. slot is NULL for a keyword's, which no result goes back from, and p
   is -1 where a call in the program passes ex, a `**h` into a rest of Symbol keys. */
int emit_ext_param_check(Compiler *c, int ci, int si, const char *name, const char *ex, const char *slot, int p, Buf *b) {
  ExtWalk w = ext_walk_param(c, si, name);
  const Scope *sc = &c->scopes[si];
  int back = slot && !w.kept && (w.answers & (1u << EXT_COPY));
  if (!slot && (w.answers & (1u << EXT_COPY))) w.kept |= 1;
  LocalVar *lv = scope_local(&c->scopes[si], name);
  for (int i = 0; i < w.nasks && p < 0; i++) if (w.asks[i].kind == 'k') w.kept |= 2;   /* (no argv here) */
  if (w.names.n || w.nasks || w.kept || back) {
    if (back) buf_printf(b, "  sp_RbVal _w%d = sp_box_nil();\n  SP_GC_ROOT_RBVAL(_w%d);\n", p, p);
    buf_puts(b, "  if (SP_UNLIKELY(sp_ext_sub_live)) {\n    static const char *const _names[] = { ");
    for (int i = 0; i < w.names.n; i++) { buf_puts(b, "\""); emit_c_escaped(b, w.names.v[i]); buf_puts(b, "\", "); }
    for (int i = 0; i < w.nasks; i++) {   /* (as fx_ext_sub_asked reads them) */
      const ExtAsk *a = &w.asks[i];
      if (a->kind == 'k') continue;
      buf_printf(b, "\"\\001%c", a->kind);
      if (a->name) emit_c_escaped(b, a->name);
      else if (a->cid >= 0) buf_printf(b, "%d", a->cid);
      buf_puts(b, "\", ");
    }
    buf_puts(b, "NULL };\n    ");
    for (int i = 0; i < w.nasks; i++)
      if (w.asks[i].kind == 'k' && p >= 0) {
        buf_printf(b, "sp_ext_sub_isa_fn(%s, argv[%d], \"%s%s", ex, w.asks[i].cid, class_ruby_name(c, ci), sc->is_cmethod ? "." : "#");
        emit_c_escaped(b, sc->name);
        buf_puts(b, "\");\n    ");
      }
    if (back) buf_printf(b, "_w%d = ", p);
    buf_printf(b, "sp_ext_sub_pass_fn(%s, ", ex);
    if (slot && ext_is_copy(lv->type)) emit_boxed_repr(c, repr_of_slot(c, lv), slot, b);
    else buf_puts(b, "sp_box_nil()");
    buf_printf(b, ", \"%s%s", class_ruby_name(c, ci), sc->is_cmethod ? "." : "#");
    emit_c_escaped(b, sc->name);
    buf_printf(b, "\", _names, %d);\n  }\n", w.kept);
  }
  sp_namelist_free(&w.names);
  free(w.asks);
  return back != 0;
}
/* The same for the keywords of the call, in the Hash kw, that method scope si takes as copies */
void emit_ext_keyword_checks(Compiler *c, int ci, int si, const char *kw, Buf *b) {
  const NodeTable *nt = c->nt;
  const Scope *sc = &c->scopes[si];
  int ps = sc->def_node >= 0 && nt_kind(nt, sc->def_node) == NK_DefNode ? nt_ref(nt, sc->def_node, "parameters") : -1, n = 0;
  const int *keys = ps >= 0 ? nt_arr(nt, ps, "keywords", &n) : NULL;
  for (int i = 0; i < n; i++) {
    const char *name = nt_str(nt, keys[i], "name");
    LocalVar *lv = name ? scope_local(&c->scopes[si], name) : NULL;
    if (!lv || !ext_is_copy(lv->type)) continue;
    char ex[16];
    snprintf(ex, sizeof ex, "_k%d", i);
    buf_printf(b, "  sp_RbVal %s = sp_box_nil();\n  if (SP_UNLIKELY(sp_ext_sub_live)) {\n    sp_bool _f = 0;\n"
                  "    %s = sp_poly_hash_get_pair_val(%s, sp_box_sym(sp_sym_intern(\"%s\")), &_f);\n    if (!_f) %s = sp_box_nil();\n  }\n",
               ex, ex, kw, c_lit_text(name), ex);
    emit_ext_param_check(c, ci, si, name, ex, NULL, 0, b);
  }
  LocalVar *rest = sc->kwrest_idx >= 0 && sc->pnames[sc->kwrest_idx] ? scope_local(&c->scopes[si], sc->pnames[sc->kwrest_idx]) : NULL;
  if (rest && ext_is_copy(rest->type)) emit_ext_param_check(c, ci, si, sc->pnames[sc->kwrest_idx], kw, NULL, 0, b);
}
/* The end of a thunk that answers res, where the copies of the parameters in `back` (a bit each) can be the result */
void emit_ext_param_back(unsigned long long back, const char *const *slots, const char *res, Buf *b) {
  buf_printf(b, "  sp_RbVal _r = %s;\n", res);
  for (int p = 0; p < 64; p++)
    if (back >> p & 1)
      buf_printf(b, "  if (_w%d.tag != SP_TAG_NIL && _r.tag == SP_TAG_OBJ && _r.v.p == (void *)%s) return sp_ext_sub_back_fn(argv[%d], _w%d, _r);\n",
                 p, slots[p], p, p);
  buf_puts(b, "  return _r;\n}\n");
}
