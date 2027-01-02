/* lir_emit.c -- compiler-free C printer and dump for verified LIR (#20000).
 *
 * Links standalone with lir.o + lir_plan.o + sp_buf.o + sp_xalloc.o.
 * Zero references to types.o, Compiler, Scope, NodeTable, Repr, or codegen.
 * Consumes a verified LirFunc + LirPlan directly; makes no placement or
 * rooting decisions of its own. */
#include "lir.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- human-readable dump ---- */

static const char *lir_type_text(const LirFunc *fn, int type) {
  return type == LIR_VOID ? "void" : fn->types[type].c_name;
}

static void lir_dump_values(const int *list, int n, Buf *out) {
  for (int i = 0; i < n; i++) buf_printf(out, "%sv%d", i ? ", " : " ", list[i]);
}

static void lir_dump_detail(const LirFunc *fn, const LirStep *step, Buf *out) {
  switch (step->op) {
    case LIR_CONST_INT: buf_printf(out, " %lld", step->u.i); break;
    case LIR_CONST_FLOAT: buf_printf(out, " %.17g", step->u.f); break;
    case LIR_CONST_BOOL: buf_puts(out, step->u.i ? " true" : " false"); break;
    case LIR_CONST_STR:
      buf_puts(out, " \"");
      for (int i = 0; i < step->u.str.len; i++) {
        unsigned char ch = (unsigned char)step->u.str.bytes[i];
        if (ch < 32 || ch > 126 || ch == '"' || ch == '\\') buf_printf(out, "\\x%02x", ch);
        else buf_putn(out, (const char *)&ch, 1);
      }
      buf_puts(out, "\"");
      break;
    case LIR_LOAD: case LIR_STORE:
      buf_printf(out, " %s", fn->locals[step->u.local].c_name);
      break;
    case LIR_LOAD_IVAR: case LIR_STORE_IVAR:
      buf_printf(out, " %s", fn->ivars[step->u.ivar].field_name);
      break;
    case LIR_LOAD_GVAR: case LIR_STORE_GVAR:
      buf_printf(out, " %s", fn->gvars[step->u.gvar].c_name);
      break;
    case LIR_BINOP:
      buf_printf(out, " %s", lir_binop_info(step->u.binop)->name);
      break;
    case LIR_UNOP:
      buf_puts(out, step->u.unop == LIR_NEG ? " neg" : " not");
      break;
    case LIR_CALL:
      buf_printf(out, " %s", fn->callees[step->u.callee].c_name);
      break;
    case LIR_CONST_NIL: case LIR_INT_TO_FLOAT: case LIR_IS_NIL: case LIR_POLL: case LIR_NOPS:
      break;
  }
}

static void lir_dump_place(const LirPlan *plan, int v, Buf *out) {
  if (!plan) return;
  if (plan->place[v] == LIR_HELD) buf_printf(out, " in _lt%d", plan->home[v]);
  else buf_puts(out, plan->place[v] == LIR_INLINE ? " inline" : " unread");
}

static void lir_dump_term(const LirFunc *fn, const LirTerm *term, Buf *out) {
  static const char *const names[] = {
    [LIR_OPEN] = "open", [LIR_JUMP] = "jump", [LIR_BRANCH] = "branch",
    [LIR_RETURN] = "return", [LIR_RETURN_VOID] = "return",
  };
  buf_printf(out, "    %s", names[term->kind]);
  if (term->value >= 0) lir_dump_values(&term->value, 1, out);
  const LirEdge *edges[2];
  for (int i = 0, n = lir_edges(term, edges); i < n; i++) {
    buf_printf(out, "%s b%d", i ? " else" : "", edges[i]->target);
    if (!edges[i]->nargs) continue;
    buf_puts(out, " with");
    lir_dump_values(lir_edge_args(fn, edges[i]), edges[i]->nargs, out);
  }
  buf_puts(out, "\n");
}

void lir_dump(const LirFunc *fn, const LirPlan *plan, Buf *out) {
  buf_printf(out, "%s: %s\n", fn->name, lir_type_text(fn, fn->ret));
  for (int i = 0; i < fn->nlocals; i++)
    buf_printf(out, "  %s %s: %s\n", fn->locals[i].is_param ? "param" : "local",
               fn->locals[i].c_name, lir_type_text(fn, fn->locals[i].type));
  if (plan && plan->nframe) {
    buf_puts(out, "  frame");
    if (plan->frame_block) buf_printf(out, " in b%d", plan->frame_block);
    buf_puts(out, ":");
    for (int i = 0; i < plan->nframe; i++) {
      if (plan->frame[i] < fn->nlocals) buf_printf(out, " %s", fn->locals[plan->frame[i]].c_name);
      else buf_printf(out, " _lt%d", plan->frame[i] - fn->nlocals);
    }
    buf_puts(out, "\n");
  }
  for (int b = 0; b < fn->nblocks; b++) {
    const LirBlock *bb = &fn->blocks[b];
    buf_printf(out, "  b%d:\n", b);
    for (int i = 0; i < bb->nparams; i++) {
      buf_printf(out, "    v%d: %s = param", bb->first_param + i, lir_type_text(fn, fn->value_types[bb->first_param + i]));
      lir_dump_place(plan, bb->first_param + i, out);
      buf_puts(out, "\n");
    }
    for (int i = 0; i < bb->nsteps; i++) {
      const LirStep *step = &bb->steps[i];
      buf_puts(out, "    ");
      if (step->value >= 0) buf_printf(out, "v%d: %s = ", step->value, lir_type_text(fn, fn->value_types[step->value]));
      buf_puts(out, lir_op_info(step->op)->name);
      lir_dump_detail(fn, step, out);
      lir_dump_values(lir_operands(fn, step), step->noperands, out);
      if (step->value >= 0) lir_dump_place(plan, step->value, out);
      if (lir_collects(fn, step)) buf_puts(out, " collects");
      buf_puts(out, "\n");
    }
    lir_dump_term(fn, &bb->term, out);
  }
}

/* ---- C printing ---- */

typedef struct {
  const LirFunc *fn;
  const LirPlan *plan;
  LirLineFn *line;
  void *context;
  Buf *out;
  const LirStep **step_of;
  unsigned char *labelled;
  unsigned char *framed;
  int *source;
  int *readers;
  int *work;
  const char *err;
} LirPrinter;

static void lir_print_name(LirPrinter *pr, int holder) {
  if (holder < pr->fn->nlocals) buf_puts(pr->out, pr->fn->locals[holder].c_name);
  else buf_printf(pr->out, "_lt%d", holder - pr->fn->nlocals);
}

static void lir_print_int(long long i, Buf *out) {
  if (i == LLONG_MIN) buf_puts(out, "(-9223372036854775807LL - 1)");
  else buf_printf(out, i < 0 ? "(%lldLL)" : "%lldLL", i);
}

static void lir_print_float(double f, Buf *out) {
  char digits[40];
  if (isnan(f)) { buf_puts(out, "((sp_float)NAN)"); return; }
  if (isinf(f)) { buf_puts(out, f < 0 ? "(-SP_FLT_INFINITY)" : "SP_FLT_INFINITY"); return; }
  for (int n = 15; n <= 17; n++) {
    snprintf(digits, sizeof digits, "%.*g", n, fabs(f));
    if (strtod(digits, NULL) == fabs(f)) break;
  }
  const char *point = strpbrk(digits, ".e") ? "" : ".0";
  buf_printf(out, signbit(f) ? "(-SP_FLT(%s%s))" : "SP_FLT(%s%s)", digits, point);
}

static void lir_print_expr(LirPrinter *pr, const LirStep *step);
static void lir_print_value(LirPrinter *pr, int v);

/* Print an ivar receiver keeping plain identifiers bare for gc_wb_insert,
   while casting NULL and parenthesizing any other inlined expression. */
static void lir_print_recv(LirPrinter *pr, int v, int owner_type) {
  if (pr->plan->place[v] == LIR_HELD) {
    buf_printf(pr->out, "_lt%d", pr->plan->home[v]);
    return;
  }
  const LirStep *s = pr->step_of[v];
  if (s->op == LIR_LOAD) {
    buf_puts(pr->out, pr->fn->locals[s->u.local].c_name);
  } else if (s->op == LIR_CONST_NIL) {
    buf_printf(pr->out, "((%s)NULL)", pr->fn->types[owner_type].c_name);
  } else {
    buf_puts(pr->out, "(");
    lir_print_expr(pr, s);
    buf_puts(pr->out, ")");
  }
}

static void lir_print_args(LirPrinter *pr, const LirStep *step) {
  for (int i = 0; i < step->noperands; i++) {
    if (i) buf_puts(pr->out, ", ");
    lir_print_value(pr, lir_operands(pr->fn, step)[i]);
  }
  buf_puts(pr->out, ")");
}

static void lir_print_expr(LirPrinter *pr, const LirStep *step) {
  Buf *out = pr->out;
  const int *operands = lir_operands(pr->fn, step);
  const char *runtime = lir_runtime_fn(pr->fn, step);
  if (runtime) {
    if (step->text && step->text[0]) buf_printf(out, "%s_at(%s, ", runtime, step->text);
    else buf_printf(out, "%s(", runtime);
    lir_print_args(pr, step);
    return;
  }
  switch (step->op) {
    case LIR_CONST_INT: lir_print_int(step->u.i, out); break;
    case LIR_CONST_FLOAT: lir_print_float(step->u.f, out); break;
    case LIR_CONST_BOOL: buf_puts(out, step->u.i ? "true" : "false"); break;
    case LIR_CONST_NIL: buf_puts(out, "NULL"); break;
    case LIR_CONST_STR:
      if (step->text && step->text[0]) buf_puts(out, step->text);
      else if (!pr->err) pr->err = "a String literal has no text";
      break;
    case LIR_LOAD:
      buf_puts(out, pr->fn->locals[step->u.local].c_name);
      break;
    case LIR_LOAD_IVAR:
      lir_print_recv(pr, operands[0], pr->fn->ivars[step->u.ivar].owner_type);
      buf_printf(out, "->%s", pr->fn->ivars[step->u.ivar].field_name);
      break;
    case LIR_LOAD_GVAR:
      buf_puts(out, pr->fn->gvars[step->u.gvar].c_name);
      break;
    case LIR_BINOP:
      buf_puts(out, "(");
      lir_print_value(pr, operands[0]);
      buf_printf(out, " %s ", lir_binop_info(step->u.binop)->c_op);
      lir_print_value(pr, operands[1]);
      buf_puts(out, ")");
      break;
    case LIR_UNOP:
      buf_puts(out, step->u.unop == LIR_NEG ? "(-" : "(!");
      lir_print_value(pr, operands[0]);
      buf_puts(out, ")");
      break;
    case LIR_INT_TO_FLOAT:
      buf_puts(out, "((sp_float)");
      lir_print_value(pr, operands[0]);
      buf_puts(out, ")");
      break;
    case LIR_IS_NIL:
      buf_puts(out, "(");
      lir_print_value(pr, operands[0]);
      buf_puts(out, " == NULL)");
      break;
    case LIR_CALL:
      buf_printf(out, "%s(", pr->fn->callees[step->u.callee].c_name);
      lir_print_args(pr, step);
      break;
    case LIR_STORE: case LIR_STORE_IVAR: case LIR_STORE_GVAR: case LIR_POLL: case LIR_NOPS:
      break;
  }
}

static void lir_print_value(LirPrinter *pr, int v) {
  if (pr->plan->place[v] == LIR_HELD) buf_printf(pr->out, "_lt%d", pr->plan->home[v]);
  else lir_print_expr(pr, pr->step_of[v]);
}

static void lir_print_line(LirPrinter *pr, int node) {
  if (pr->line && node >= 0) pr->line(pr->context, node, pr->out);
}

static void lir_print_step(LirPrinter *pr, const LirStep *step) {
  int held = step->value >= 0 && pr->plan->place[step->value] == LIR_HELD;
  if (step->op != LIR_POLL && step->text && !pr->err) {
    if (!lir_takes_text(pr->fn, step)) pr->err = "a step that takes no text has one";
    else if (!step->text[0]) pr->err = "a step has empty text";
  }
  if (!held && lir_placing(pr->fn, step) != LIR_STAYS) return;
  lir_print_line(pr, step->node);
  buf_puts(pr->out, "    ");
  if (held) buf_printf(pr->out, "_lt%d = ", pr->plan->home[step->value]);
  else if (step->op == LIR_LOAD_IVAR || step->op == LIR_LOAD_GVAR) buf_puts(pr->out, "(void)");
  if (step->op == LIR_STORE) {
    buf_printf(pr->out, "%s = ", pr->fn->locals[step->u.local].c_name);
    lir_print_value(pr, lir_operands(pr->fn, step)[0]);
  } else if (step->op == LIR_STORE_IVAR) {
    const int *ops = lir_operands(pr->fn, step);
    lir_print_recv(pr, ops[0], pr->fn->ivars[step->u.ivar].owner_type);
    buf_printf(pr->out, "->%s = ", pr->fn->ivars[step->u.ivar].field_name);
    lir_print_value(pr, ops[1]);
  } else if (step->op == LIR_STORE_GVAR) {
    const LirGvar *gv = &pr->fn->gvars[step->u.gvar];
    buf_printf(pr->out, "%s = ", gv->c_name);
    lir_print_value(pr, lir_operands(pr->fn, step)[0]);
    if (gv->def_flag) buf_printf(pr->out, "; %s = 1", gv->def_flag);
  } else if (step->op == LIR_POLL) {
    buf_puts(pr->out, step->text);
  } else {
    lir_print_expr(pr, step);
  }
  buf_puts(pr->out, ";\n");
}

static int lir_print_copy(LirPrinter *pr, int to, int nwork) {
  int from = pr->source[to];
  buf_printf(pr->out, "    _lt%d = _lt%d;\n", to, from);
  pr->source[to] = -1;
  if (!--pr->readers[from] && pr->source[from] >= 0) pr->work[nwork++] = from;
  return nwork;
}

static void lir_print_edge_args(LirPrinter *pr, const LirEdge *e) {
  const LirPlan *plan = pr->plan;
  const int *args = lir_edge_args(pr->fn, e);
  int first = pr->fn->blocks[e->target].first_param, nwork = 0;
  for (int i = 0; i < e->nargs; i++) {
    if (plan->place[first + i] != LIR_HELD || plan->place[args[i]] != LIR_HELD ||
        plan->home[first + i] == plan->home[args[i]]) continue;
    pr->source[plan->home[first + i]] = plan->home[args[i]];
    pr->readers[plan->home[args[i]]]++;
  }
  for (int i = 0; i < e->nargs; i++) {
    int to = plan->home[first + i];
    if (to >= 0 && pr->source[to] >= 0 && !pr->readers[to]) pr->work[nwork++] = to;
  }
  while (nwork) { int to = pr->work[--nwork]; nwork = lir_print_copy(pr, to, nwork); }
  for (int i = 0; i < e->nargs; i++) {
    int aside = plan->home[first + i];
    if (aside < 0 || pr->source[aside] < 0) continue;
    buf_printf(pr->out, "    { %s _lc = _lt%d;\n", pr->fn->types[plan->home_types[aside]].c_name, aside);
    int to = aside;
    for (; pr->source[to] != aside; to = pr->work[0]) lir_print_copy(pr, to, 0);
    buf_printf(pr->out, "    _lt%d = _lc; }\n", to);
    pr->source[to] = -1;
    pr->readers[aside] = 0;
  }
  for (int i = 0; i < e->nargs; i++) {
    if (plan->place[first + i] != LIR_HELD || plan->place[args[i]] == LIR_HELD) continue;
    buf_printf(pr->out, "    _lt%d = ", plan->home[first + i]);
    lir_print_value(pr, args[i]);
    buf_puts(pr->out, ";\n");
  }
}

static int lir_edge_writes(const LirPrinter *pr, const LirEdge *e) {
  const LirPlan *plan = pr->plan;
  int first = pr->fn->blocks[e->target].first_param;
  const int *args = lir_edge_args(pr->fn, e);
  for (int i = 0; i < e->nargs; i++) {
    if (plan->place[first + i] != LIR_HELD) continue;
    if (plan->place[args[i]] != LIR_HELD || plan->home[first + i] != plan->home[args[i]]) return 1;
  }
  return 0;
}

static int lir_leaves_on_false(const LirTerm *term, int b) {
  return term->edge.target == b + 1 && term->other.target != b + 1;
}

static void lir_print_goto(LirPrinter *pr, int target) { buf_printf(pr->out, "goto _lb%d;", target); }

static void lir_print_end(LirPrinter *pr, int b) {
  const LirTerm *term = &pr->fn->blocks[b].term;
  const LirEdge *stays = &term->edge;
  Buf *out = pr->out;
  if (term->kind != LIR_JUMP) lir_print_line(pr, term->node);
  switch (term->kind) {
    case LIR_RETURN:
      buf_puts(out, "    return ");
      lir_print_value(pr, term->value);
      buf_puts(out, ";\n");
      return;
    case LIR_RETURN_VOID: buf_puts(out, "    return;\n"); return;
    case LIR_OPEN: return;
    case LIR_BRANCH: {
      int flip = lir_leaves_on_false(term, b);
      const LirEdge *leaves = flip ? &term->other : &term->edge;
      if (!flip) stays = &term->other;
      buf_puts(out, flip ? "    if (!(" : "    if (");
      lir_print_value(pr, term->value);
      buf_puts(out, flip ? ")) " : ") ");
      if (lir_edge_writes(pr, leaves)) {
        buf_puts(out, "{\n");
        lir_print_edge_args(pr, leaves);
        buf_puts(out, "    ");
        lir_print_goto(pr, leaves->target);
        buf_puts(out, "\n    }\n");
      } else {
        lir_print_goto(pr, leaves->target);
        buf_puts(out, "\n");
      }
      break;
    }
    case LIR_JUMP: break;
  }
  lir_print_edge_args(pr, stays);
  if (stays->target == b + 1) return;
  buf_puts(out, "    ");
  lir_print_goto(pr, stays->target);
  buf_puts(out, "\n");
}

static void lir_find_labels(LirPrinter *pr) {
  for (int b = 0; b < pr->fn->nblocks; b++) {
    const LirTerm *term = &pr->fn->blocks[b].term;
    const LirEdge *edges[2];
    int n = lir_edges(term, edges);
    if (n == 2) pr->labelled[(lir_leaves_on_false(term, b) ? &term->other : &term->edge)->target] = 1;
    for (int i = 0; i < n; i++) if (edges[i]->target != b + 1) pr->labelled[edges[i]->target] = 1;
  }
}

static const char *lir_zero(int type) {
  return type == LIR_INT ? "0" : type == LIR_FLOAT ? "SP_FLT(0.0)" : type == LIR_BOOL ? "false" : "NULL";
}

static void lir_print_declarations(LirPrinter *pr) {
  const LirFunc *fn = pr->fn;
  for (int h = 0; h < fn->nlocals + pr->plan->nhomes; h++) {
    int type = lir_holder_type(pr->fn, pr->plan, h);
    if (h < fn->nlocals && fn->locals[h].is_param) continue;
    buf_printf(pr->out, "    %s ", fn->types[type].c_name);
    lir_print_name(pr, h);
    if (pr->framed[h]) buf_puts(pr->out, ";\n");
    else buf_printf(pr->out, " = %s;\n", lir_zero(type));
  }
}

static void lir_print_frame(LirPrinter *pr) {
  const LirPlan *plan = pr->plan;
  buf_printf(pr->out, "    _gcf.h = (sp_gc_frame_hdr){0, %d};\n", plan->nframe);
  for (int i = 0; i < plan->nframe; i++) {
    if (pr->framed[plan->frame[i]]) {
      buf_puts(pr->out, "    ");
      lir_print_name(pr, plan->frame[i]);
      buf_puts(pr->out, " = NULL;\n");
    }
    buf_printf(pr->out, "    _gcf.p[%d] = SP_GC_ENTRY_PTR(", i);
    lir_print_name(pr, plan->frame[i]);
    buf_puts(pr->out, ");\n");
  }
  buf_puts(pr->out, "    SP_GC_ROOT_FRAME(_gcf);\n");
}

const char *lir_print(const LirFunc *fn, const LirPlan *plan, LirLineFn *line, void *context, Buf *out) {
  size_t nhomes = (size_t)plan->nhomes + 1;
  LirPrinter pr = { .fn = fn, .plan = plan, .line = line, .context = context, .out = out };
  pr.step_of = sp_xcalloc((size_t)fn->nvalues + 1, sizeof *pr.step_of);
  pr.labelled = sp_xcalloc((size_t)fn->nblocks + 1, 1);
  pr.source = sp_xmalloc(sizeof(int) * nhomes);
  pr.readers = sp_xcalloc(nhomes, sizeof(int));
  pr.work = sp_xcalloc(nhomes, sizeof(int));
  for (int i = 0; i < plan->nhomes; i++) pr.source[i] = -1;
  for (int b = 0; b < fn->nblocks; b++)
    for (int i = 0; i < fn->blocks[b].nsteps; i++)
      if (fn->blocks[b].steps[i].value >= 0) pr.step_of[fn->blocks[b].steps[i].value] = &fn->blocks[b].steps[i];
  pr.framed = sp_xcalloc((size_t)fn->nlocals + nhomes, 1);
  for (int i = 0; i < plan->nframe; i++) {
    int h = plan->frame[i];
    pr.framed[h] = (unsigned char)(h >= fn->nlocals || !fn->locals[h].is_param);
  }
  lir_find_labels(&pr);
  buf_puts(out, " {\n");
  if (plan->nframe) {
    buf_puts(out, "    SP_GC_SAVE();\n");
    buf_printf(out, "    struct { sp_gc_frame_hdr h; void **p[%d]; } _gcf;\n", plan->nframe);
  }
  lir_print_declarations(&pr);
  for (int b = 0; b < fn->nblocks; b++) {
    if (pr.labelled[b]) buf_printf(out, "  _lb%d:;\n", b);
    if (plan->nframe && b == plan->frame_block) lir_print_frame(&pr);
    for (int i = 0; i < fn->blocks[b].nsteps; i++) lir_print_step(&pr, &fn->blocks[b].steps[i]);
    lir_print_end(&pr, b);
  }
  buf_puts(out, "}\n");
  free(pr.step_of); free(pr.framed); free(pr.labelled); free(pr.source); free(pr.readers); free(pr.work);
  return pr.err;
}
