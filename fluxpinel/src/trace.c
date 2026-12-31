/* trace.c: method and block events for lib/fluxpinel/trace_point.rb.
   Each fiber suppresses events while a hook runs. */
static int fx_tp_state(void) { return fx_tp_on && !fx_fs()->in_tp ? fx_tp_on : 0; }

__attribute__((used)) void fx_tp_mask(sp_int bits) { fx_tp_on = (int)bits; }
__attribute__((used)) void fx_tp_enter(void) { fx_fs()->in_tp = 1; }
__attribute__((used)) void fx_tp_leave(void) { fx_fs()->in_tp = 0; }

static sp_RbVal fx_tp_params(const pm_node_t *scope) {
  if (PM_NODE_TYPE_P(scope, PM_DEF_NODE)) return fx_params_list(((const pm_def_node_t *)scope)->parameters);
  FxBlock b = {0};
  b.node = scope;
  return fx_block_params(&b);
}

static void fx_tp_at(int ev, FxFrame *f, const pm_node_t *scope, int line, sp_RbVal value) {
  SP_GC_SAVE();
  SP_GC_ROOT_RBVAL(value);
  sp_RbVal tp = sp_box_nil();
  SP_GC_ROOT_RBVAL(tp);
  if (!fx_const_lookup(L.object, sp_sym_intern("TracePoint"), &tp)) return;
  const char *path = fx_source_of(scope)->path;
  const FxMethod *m = f->method;
  sp_RbVal argv[11];
  for (int i = 0; i < 11; i++) {
    argv[i] = sp_box_nil();
    _sp_gc_root_push((void **)((uintptr_t)&argv[i] | (uintptr_t)1));
  }
  argv[0] = sp_box_int(ev);
  argv[1] = fx_new_string((const uint8_t *)path, strlen(path));
  argv[2] = sp_box_int(line);
  if (m) {
    argv[3] = sp_box_sym(m->orig != FX_NO_SYM ? m->orig : m->name);
    argv[4] = sp_box_sym(m->name);
    argv[5] = fx_class_box(m->single ? fx_meta_of(m->owner) : m->owner);
  }
  argv[6] = f->self;
  argv[7] = value;
  argv[8] = sp_box_int(fx_line(scope));
  argv[9] = fx_tp_params(scope);
  argv[10] = fx_binding_new(f, sp_re_home(), path, line);
  /* the block can call, return and jump by itself: what is under way here waits */
  const FxCtl ctl = L.ctl;
  sp_RbVal ctl_val = L.ctl_val;
  SP_GC_ROOT_RBVAL(ctl_val);
  const void *ctl_target = L.ctl_target, *kw = L.kwhash, *flagged = fx_flagged_kw;
  L.ctl = FX_CTL_NONE;
  L.kwhash = NULL;
  fx_flagged_kw = NULL;
  fx_fs()->in_tp = 1;   /* __fire__ clears it, after a raise in a block too */
  fx_send(tp, "__fire__", 11, argv);
  L.ctl = ctl;
  L.ctl_val = ctl_val;
  L.ctl_target = ctl_target;
  L.kwhash = kw;
  fx_flagged_kw = flagged;
}

/* The body of a def or a block, whose node is scope, in its frame
   f, with the event in before it and out after it, however it ends. A
   method that define_method made gives those of a method around those of
   its block. */
static sp_RbVal fx_tp_eval(FxFrame *f, const pm_node_t *scope, const pm_node_t *body, int in, int out) {
  const int on = fx_tp_state();
  const int inner = in == FX_TP_CALL && !PM_NODE_TYPE_P(scope, PM_DEF_NODE);
#define FX_TP_BODY() (inner ? fx_tp_eval(f, scope, body, FX_TP_B_CALL, FX_TP_B_RETURN) : body ? fx_eval(f, body) : sp_box_nil())
  if (!(on & (in | out)) || fx_library_code(scope)) return FX_TP_BODY();
  SP_GC_SAVE();
  if (on & in) fx_tp_at(in, f, scope, fx_line(scope), sp_box_nil());
  if (!(on & out)) return FX_TP_BODY();
  sp_RbVal v = sp_box_nil();
  SP_GC_ROOT_RBVAL(v);
  const int depth = fx_fs()->depth;
  FX_TRY_PUSH();
  if (setjmp(sp_exc_stack[sp_exc_top - 1]) == 0) {
    v = FX_TP_BODY();
    sp_exc_top--;
  } else {
    FX_TRY_LANDED(depth);
    const int kind = sp_unwind_kind, target = sp_unwind_target, exc_top = sp_unwind_exc_top;
    __typeof__(sp_unwind_home) const home = sp_unwind_home;
    const pm_node_t *at = f->fs->tr[f->depth].at;
    L.ctl = FX_CTL_NONE;
    sp_unwind_kind = SP_UNWIND_NONE;
    if (fx_tp_state() & out) fx_tp_at(out, f, scope, fx_line(at ? at : scope), sp_box_nil());
    if (kind != SP_UNWIND_NONE) {
      sp_unwind_kind = kind;
      sp_unwind_target = target;
      sp_unwind_exc_top = exc_top;
      sp_unwind_home = home;
      sp_unwind_resume();
    }
    fx_reraise(fx_caught());
  }
  if (!(fx_tp_state() & out)) return v;
  const int ret = L.ctl == FX_CTL_RETURN && L.ctl_target == f, next = L.ctl == FX_CTL_NEXT;
  const pm_node_t *at = f->fs->tr[f->depth].at;
  /* the line of a `return`, or of the end of the scope */
  const pm_parser_t *p = &fx_source_of(scope)->parser;
  const int line = ret && at ? fx_line(at) : pm_newline_list_line_column(&p->newline_list, scope->location.end - 1, p->start_line).line;
  fx_tp_at(out, f, scope, line, ret || next ? L.ctl_val : L.ctl == FX_CTL_NONE ? v : sp_box_nil());
  return v;
#undef FX_TP_BODY
}
