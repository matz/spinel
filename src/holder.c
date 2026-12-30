/* holder.c -- the variable a node names, and its C slot (see holder.h). */

#include <string.h>
#include "holder.h"
#include "builtin_names.h"
#include "codegen_internal.h"
#include "analyze_internal.h"

HolderKind holder_kind_of(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  if (t & NTK_LOCAL)      return HK_LOCAL;
  if (t & NTK_IVAR)       return HK_IVAR;
  if (t & NTK_GVAR)       return HK_GVAR;
  if (t & NTK_CVAR)       return HK_CVAR;
  if (t & NTK_CONST_SLOT) return HK_CONST;
  return HK_NONE;
}

int holder_static_node(NodeKind k) {
  uint32_t t = nt_kind_traits(k);
  return (t & (NTK_GVAR | NTK_CVAR | NTK_CONST_SLOT)) != 0 && !(t & NTK_TARGET) &&
         !((t & NTK_CPATH) && (t & NTK_ASSIGN_W));
}

int holder_scope_class(const Compiler *c, int node, int body) {
  Scope *s = comp_scope_of((Compiler *)c, node);
  if (!s) return -1;
  int k = s->class_id >= 0 ? s->class_id : body;
  if (k < 0) k = c->toplevel_class;
  return k;
}

int holder_cbody(const Compiler *c, int node) {
  return c->node_cbody && node >= 0 && node < c->node_cap ? c->node_cbody[node] : -1;
}

int holder_cvar_class(const Compiler *c, int node, int body) {
  /* CRuby looks a class variable up from the cref, the class or module
     body the code is written in, which the record answers for every node
     it placed: a class builder's block (`S = Struct.new(:a) do`,
     Data.define, Class.new, Module.new) takes the class as self but keeps
     the cref it is written in, and so do the methods defined there. Main's
     top level is the Toplevel's, which holds the top-level class
     variables. A node the record did not place keeps its scope's class. */
  int cref = elab_cvar_cref_at((Compiler *)c, node);
  return cref >= 0 ? cref : cref == -1 ? c->toplevel_class : holder_scope_class(c, node, body);
}

int holder_cvar_class_in_body(const Compiler *c, int node) {
  Scope *s = comp_scope_of((Compiler *)c, node);
  int body = holder_cbody(c, node);
  return s && (s->class_id >= 0 || body >= 0) ? holder_cvar_class(c, node, body) : -1;
}

int holder_cvar_owner(const Compiler *c, int node, const char *nm, int body) {
  int k = nm ? holder_cvar_class(c, node, body) : -1;
  return k >= 0 ? comp_cvar_owner(c, k, nm) : -1;
}

static int holder_ivar_at(const Compiler *c, int cid, const char *name, int mask, int idx, int bare, HolderRef *out) {
  int valid_cid = cid >= 0 && cid < c->nclasses;
  const ClassInfo *ci = valid_cid ? &c->classes[cid] : NULL;
  if (!out) return idx >= 0;
  memset(out, 0, sizeof *out);
  out->kind = HK_IVAR;
  out->node = -1;
  out->name = name;
  out->cid = valid_cid ? cid : -1;
  out->cls_slot = (unsigned char)(mask == IVS_CLASS ||
                  (mask != IVS_INST && idx >= 0 && comp_ivar_on(ci, idx, IVS_CLASS) && !comp_ivar_on(ci, idx, IVS_INST)));
  out->idx = idx;
  if (!bare) out->r = repr_of_holder(c, out);
  return idx >= 0;
}

static int holder_ivar_named_impl(const Compiler *c, int cid, const char *name, int side, int bare, HolderRef *out) {
  int valid_cid = cid >= 0 && cid < c->nclasses;
  int mask = side & (IVS_INST | IVS_CLASS);
  ClassInfo *ci = valid_cid && name && mask ? &((Compiler *)c)->classes[cid] : NULL;
  int idx = !ci ? -1
          : mask == (IVS_INST | IVS_CLASS) ? comp_ivar_index(ci, name)
          : mask == IVS_CLASS ? comp_class_ivar_index(ci, name)
          : comp_inst_ivar_index(ci, name);
  return holder_ivar_at(c, cid, name, mask, idx, bare, out);
}

int holder_ivar_named(const Compiler *c, int cid, const char *name, int side, HolderRef *out) {
  return holder_ivar_named_impl(c, cid, name, side, 0, out);
}

int holder_ivar_slot(const Compiler *c, int cid, const char *name, int side, HolderRef *out) {
  return holder_ivar_named_impl(c, cid, name, side, 1, out);
}

ClassIvarSlot holder_class_ivar(Compiler *c, int cid, const char *name, HolderRef *out) {
  if (cid < 0 || cid >= c->nclasses || !name || name[0] != '@') return CIV_NONE;
  ClassInfo *ci = &c->classes[cid];
  /* (the reopened Class's and Module's are each builtin class's own, and the top level's are main's) */
  if (cid == comp_core_class(c, CORE_CLASS_REOPEN) || cid == module_reopen_class(c) || cid == c->toplevel_class) return CIV_NONE;
  const char *base = name + 1;
  if ((comp_is_sg_reader(ci, base) || comp_is_sg_writer(ci, base)) && !comp_is_sg_civ(ci, base))
    return CIV_ACCESSOR;
  return holder_ivar_named(c, cid, name, IVS_CLASS, out) ? CIV_DECLARED : CIV_NONE;
}

int holder_builtin_class_ivar(Compiler *c, const char *name, HolderRef *out) {
  return holder_ivar_named(c, comp_core_class(c, CORE_CLASS_REOPEN), name, IVS_CLASS, out) ||
         holder_ivar_named(c, module_reopen_class(c), name, IVS_CLASS, out);
}

int holder_shared_module_ivar(Compiler *c, int cid, const char *name) {
  if (cid < 0 || cid != comp_core_class(c, CORE_CLASS_REOPEN)) return -1;
  int mm = module_reopen_class(c);
  HolderRef a, b;
  if (mm < 0 || mm == cid || !holder_ivar_named(c, cid, name, IVS_CLASS, &a) ||
      !holder_ivar_named(c, mm, name, IVS_CLASS, &b)) return -1;
  /* An unknown slot defaults to int but lacks an optional int's nil bit. */
  return a.r.as_ty == b.r.as_ty ? mm : -1;
}

int holder_ivar_attr(const Compiler *c, int cid, const char *base, HolderRef *out) {
  ClassInfo *ci = base && cid >= 0 && cid < c->nclasses ? &c->classes[cid] : NULL;
  int idx = ci ? comp_attr_ivar_index(ci, base) : -1;
  return holder_ivar_at(c, cid, idx >= 0 ? ci->ivars[idx] : NULL, IVS_INST | IVS_CLASS, idx, 0, out);
}

void holder_ivar(const Compiler *c, int node, int cid, int cls_slot, HolderRef *out) {
  /* (the side's own entry: a class-level ivar is no instance's field) */
  holder_ivar_named_impl(c, cid, nt_str(c->nt, node, "name"), cls_slot ? IVS_CLASS : IVS_INST, 0, out);
  out->node = node;
}

int holder_gvar(const Compiler *c, const char *name, HolderRef *out) {
  LocalVar *lv = name ? comp_gvar((Compiler *)c, name) : NULL;
  if (!out) return lv != NULL;
  memset(out, 0, sizeof *out);
  out->cid = out->idx = -1;
  out->kind = HK_GVAR;
  out->node = -1;
  out->name = name;
  out->lv = lv;
  out->runtime_owned = (unsigned char)(gvar_name_runtime_owned(name) ||
                                       (lv && gvar_name_runtime_owned(lv->name)));
  out->r = repr_of_holder(c, out);
  return lv != NULL;
}

int holder_cvar(const Compiler *c, int cid, const char *name, HolderRef *out) {
  int valid_cid = cid >= 0 && cid < c->nclasses;
  ClassInfo *ci = valid_cid && name ? &((Compiler *)c)->classes[cid] : NULL;
  int idx = ci ? comp_cvar_index(ci, name) : -1;
  if (!out) return idx >= 0;
  memset(out, 0, sizeof *out);
  out->kind = HK_CVAR;
  out->node = -1;
  out->name = name;
  out->cid = valid_cid ? cid : -1;
  out->idx = idx;
  out->r = repr_of_holder(c, out);
  return idx >= 0;
}

static int holder_const_impl(const Compiler *c, int node, const char *key, int bare, HolderRef *out) {
  LocalVar *lv = key ? comp_const((Compiler *)c, key) : NULL;
  if (!out) return lv != NULL;
  memset(out, 0, sizeof *out);
  out->cid = out->idx = -1;
  out->kind = HK_CONST;
  out->node = node;
  out->name = key;
  out->lv = lv;
  if (!bare) out->r = repr_of_holder(c, out);
  return lv != NULL;
}

int holder_const(const Compiler *c, int node, const char *key, HolderRef *out) {
  return holder_const_impl(c, node, key, 0, out);
}

int holder_const_slot(const Compiler *c, int node, const char *key, HolderRef *out) {
  return holder_const_impl(c, node, key, 1, out);
}

/* Is constant path `id` read off a Class VALUE (`k::BUF`, `pick::BUF`,
   `[A, B].each { |k| k::BUF }`), not off a written constant? prt is its
   parent's type as the caller knows it (repr_of's in the emitters,
   infer_type's in the analysis). Which constant it names is the run time's:
   the class the value carries owns it, so the read has no one slot
   (emit_constant_value switches on the class, the analysis types the
   agreement of the owners', and a holder answers none). A constant that
   HOLDS a class (`BLOCK = Probe::Block; BLOCK::CODE`) is a value too; a
   leaf the record bound to one member's slot (const_leaf_bound) is that
   constant's. */
int const_path_on_class_value(const Compiler *c, int id, TyKind prt) {
  Compiler *mc = (Compiler *)c;
  const NodeTable *nt = c->nt;
  if ((nt_kind(nt, id) != NK_ConstantPathNode && nt_kind(nt, id) != NK_ConstantPathTargetNode) ||
      !const_key_at(mc, id)) return 0;
  int par = nt_ref(nt, id, "parent");
  NodeKind pk = par >= 0 ? nt_kind(nt, par) : NK_NONE;
  if (par < 0 || ((nt_is_const_ref_kind(pk)) &&
                  !(pk == NK_ConstantReadNode && an_const_read_is_value(mc, par)))) return 0;
  return (prt == TY_CLASS || prt == TY_POLY) && !const_leaf_bound(mc, id);
}

static int holder_of_node_impl(const Compiler *c, int node, int body, int bare, HolderRef *out);
int holder_of_node(const Compiler *c, int node, HolderRef *out) {
  return holder_of_node_impl(c, node, holder_cbody(c, node), 0, out);
}
int cvar_holder_unset(const Compiler *c, const HolderRef *h) {
  return h->kind == HK_CVAR && h->idx < 0 && !c->cvar_set_unplaced;
}
int cvar_read_raises(const Compiler *c, int node) {
  NodeKind k = node >= 0 ? nt_kind(c->nt, node) : NK_NONE;
  HolderRef h;
  return (k == NK_ClassVariableReadNode || k == NK_ClassVariableOperatorWriteNode ||
          k == NK_ClassVariableAndWriteNode) &&
         holder_of_node(c, node, &h) && cvar_holder_unset(c, &h);
}
int cvar_read_may_raise(const Compiler *c, int node) {
  HolderRef h;
  if (cvar_read_raises(c, node)) return 1;
  return node >= 0 && nt_kind(c->nt, node) == NK_ClassVariableReadNode && holder_of_node(c, node, &h) &&
         h.kind == HK_CVAR && cvar_may_be_missing((Compiler *)c, h.name);
}
/* The holder alone, its representation left zero: for a caller that wants
   the slot and not how it is stored (the alias widening asks it of every
   aliasing write in every round, and the ivar's nil-byte family walk
   behind each Repr was most of its time) */
int holder_of_node_slot(const Compiler *c, int node, HolderRef *out) {
  return holder_of_node_impl(c, node, holder_cbody(c, node), 1, out);
}

int holder_ie_class_id(void) { return sp_be_ie_class_id(); }

int holder_ivar_side(const Compiler *c, int node, int *cid) {
  Compiler *mc = (Compiler *)c;
  *cid = -1;
  /* (an ivar in an instance_eval/exec splice is the
     rebound receiver's, whatever scope the block sits in: `K.new(s)
     .instance_exec { @name }` read the surrounding scope's slot facts for
     K's @name) */
  int iec = ie_class_of(mc, node);
  if (iec >= 0) { *cid = iec; return IVS_INST; }
  Scope *s = comp_scope_of(mc, node);
  if (!s) return 0;
  /* (the splice being emitted: a block an instance_eval trampoline inlines
     at its call runs on the trampoline's receiver; a method of a class
     inlined into it, whose scope is its class's, reads its own ivars) */
  int be_ie = sp_be_ie_class_id();
  if (be_ie >= 0 && s->class_id < 0 && !s->is_cmethod) { *cid = be_ie; return IVS_INST; }
  if (s->is_cmethod) { *cid = s->class_id; return s->class_id >= 0 ? IVS_CLASS : 0; }
  if (s->class_id >= 0) { *cid = s->class_id; return IVS_INST; }
  /* a block or a proc written in a class or module body holds the body
     class's own slot */
  int body = holder_cbody(c, node);
  *cid = body >= 0 ? body : c->toplevel_class;
  return *cid >= 0 ? IVS_CLASS : 0;
}

int ivar_node_classes(const Compiler *c, int node, int *out, int max, int *side, int *poly) {
  Compiler *mc = (Compiler *)c;
  int sd;
  if (!side) side = &sd;
  if (poly) *poly = 0;
  if (ie_class_of(mc, node) < -1) {
    /* a boxed receiver: each class it can be, or none where they are not
       known (the lexical class is not its) */
    int n = ie_poly_classes_at(mc, node, out, max);
    if (poly) *poly = 1;
    *side = n > 0 ? IVS_INST : 0;
    return n;
  }
  int cid;
  *side = holder_ivar_side(c, node, &cid);
  if (!*side || cid < 0 || max < 1) return 0;
  out[0] = cid;
  return 1;
}

int holder_of_node_in(const Compiler *c, int node, int body, HolderRef *out) {
  return holder_of_node_impl(c, node, body, 0, out);
}

static int holder_of_node_impl(const Compiler *c, int node, int body, int bare, HolderRef *out) {
  Compiler *mc = (Compiler *)c;
  NodeKind nk = node >= 0 ? nt_kind(c->nt, node) : NK_NONE;
  HolderKind hk = holder_kind_of(nk);
  int key_node = nt_slot_node(c->nt, node);
  const char *nm = hk != HK_NONE && key_node >= 0 ? key_name(c, key_node) : NULL;
  /* *out is defined on every answer: a caller may spell it whatever this
     answered */
  memset(out, 0, sizeof *out);
  out->cid = out->idx = -1;
  if (!nm) return 0;
  if (hk == HK_IVAR) {
    int cid, side = holder_ivar_side(c, node, &cid);
    if (!side) return 0;
    holder_ivar_named_impl(c, cid, nt_str(c->nt, node, "name"), side, bare, out);
    out->node = node;
    return 1;
  }
  out->kind = (unsigned char)hk;
  out->node = node;
  out->name = nm;
  switch (hk) {
  case HK_LOCAL: {
    Scope *s = comp_scope_of(mc, node);
    SpSymId sym = nt_name_sym(c->nt, key_node);
    out->lv = !s ? NULL
            : (sym && nm == nt_sym_cstr(c->nt, sym)) ? scope_local_sym(c->nt, s, sym)
            : scope_local(s, nm);
    if (!out->lv) return 0;
    break;
  }
  case HK_GVAR: {
    const char *rn = nm[0] == '$' ? comp_resolve_gvar(mc, nm + 1) : NULL;
    out->runtime_owned = (unsigned char)(gvar_runtime_owned(nm) || gvar_name_runtime_owned(rn));
    out->lv = rn ? comp_gvar(mc, rn) : NULL;
    if (!out->lv) return 0;
    break;
  }
  case HK_CONST:
    /* `File::SEPARATOR`: a builtin's own constant, or a path the top level
       alone defines, is no slot of a program constant of the leaf's name
       (emit_constant_expr reads it so) */
    if (nk == NK_ConstantPathNode &&
        (const_path_in_closed_builtin(mc, node) || const_path_misses_toplevel(mc, node) || const_path_is_private(mc, node)))
      return 0;
    /* `k::BUF` off a Class value: the class the value carries owns the
       constant, so there is no one slot (emit_constant_value switches;
       operator / or / and path writes have no receiver dispatch and refuse
       unless the load record statically resolved the target or its constant
       alias parent, e.g. `O = Object; O::O2 ||= 21`) */
    if (nk == NK_ConstantPathNode &&
        const_path_on_class_value(c, key_node, repr_as_ty(c, nt_ref(c->nt, key_node, "parent")))) return 0;
    if ((nk == NK_ConstantPathOperatorWriteNode || nk == NK_ConstantPathOrWriteNode ||
         nk == NK_ConstantPathAndWriteNode) &&
        const_path_on_class_value(c, key_node, repr_as_ty(c, nt_ref(c->nt, key_node, "parent")))) {
      int par = nt_ref(c->nt, key_node, "parent"), core = -1;
      int bound = elab_const_node_id(mc, key_node) >= 0 ||
                  (par >= 0 && nt_is_const_ref_kind(nt_kind(c->nt, par)) &&
                   (elab_class_ref_at(mc, par, &core) >= -1 || core >= 0 || elab_class_ref_one(mc, par) >= 0));
      if (!bound) return 0;
    }
    out->lv = comp_const(mc, const_key_at(mc, key_node));
    if (!out->lv) return 0;
    break;
  case HK_CVAR:
    out->cid = holder_cvar_owner(c, node, nm, body);
    if (out->cid < 0) return 0;
    out->idx = comp_cvar_index(&c->classes[out->cid], nm);
    break;
  default:
    return 0;
  }
  if (!bare) out->r = repr_of_holder(c, out);
  return 1;
}

Repr repr_of_holder(const Compiler *c, const HolderRef *h) {
  Repr r;
  switch (h->kind) {
  case HK_LOCAL: case HK_CONST:
    if (h->lv) return repr_of_slot(c, h->lv);
    break;
  case HK_GVAR:
    if (h->lv) {
      r = repr_of_slot(c, h->lv);
      if (gvar_is_oint((Compiler *)c, h->lv)) {
        r.kind = RK_OPT;
        r.may_nil = 1;
      }
      return r;
    }
    break;
  case HK_IVAR:
    if (h->idx >= 0) return repr_of_ivar(c, h->cid, h->idx);
    break;
  case HK_CVAR:
    if (h->idx >= 0) return repr_of_cvar(c, h->cid, h->idx);
    break;
  default:
    break;
  }
  memset(&r, 0, sizeof r);
  r.ty = r.as_ty = r.narrowed = r.elem = r.key = r.val = r.range = TY_UNKNOWN;
  r.kind = RK_NONE;
  r.untyped = 1;
  return r;
}

int holder_slot_buf(Compiler *c, const HolderRef *h, Buf *b) {
  switch (h->kind) {
  case HK_LOCAL:
    /* via emit_local_ref: a celled or captured local derefs its cell */
    if (b) emit_local_ref(c, h->node, h->name, b);
    return 1;
  case HK_IVAR:
    if (!b) return 1;
    if (h->cls_slot) buf_printf(b, "civ_%s_%s", comp_class_sym(&c->classes[h->cid]), iv_c(h->name + 1));
    else buf_printf(b, "%s%siv_%s", g_cg.self.self, g_cg.self.self_deref, iv_c(h->name + 1));
    return 1;
  case HK_GVAR:
    if (b) buf_printf(b, "gv_%s", h->lv->name);
    return 1;
  case HK_CONST: {
    /* a constant not assigned yet is a NameError at the read; the text stays an lvalue */
    if (!b) return 1;
    int cptr = view_const_slot(c, h->node);   /* its slot, held by emit_const_recv_wrap */
    if (cptr) buf_printf(b, "(*_p%d)", cptr);
    else if (!emit_const_cmx_slot_read(c, h->node, h->lv, b)) emit_const_slot_read(c, h->node, h->lv, h->lv->name, 0, 0, b);
    return 1;
  }
  case HK_CVAR:
    if (b) buf_printf(b, "cvar_%s_%s", comp_class_sym(&c->classes[h->cid]), h->name + 2);
    return 1;
  default:
    return 0;
  }
}

int holder_static_handle_buf(Compiler *c, int node, Buf *b) {
  HolderRef h;
  if (!holder_static_node(nt_kind(c->nt, node)) || !holder_of_node(c, node, &h) || !h.r.handle)
    return 0;
  return holder_slot_buf(c, &h, b);
}

int main_ivars_ordered(Compiler *c) {
  static const NodeTable *seen_nt;
  static int seen_count = -1, ans;
  if (seen_nt == c->nt && seen_count == c->nt->count) return ans;
  static const char *const names[] = { "instance_variables", "remove_instance_variable" };
  ans = 0;
  for (int i = 0; i < 2 && !ans; i++)
    for (int id = an_calls_named_first(c, names[i]); id >= 0 && !ans; id = an_calls_named_next(id)) {
      int r = nt_ref(c->nt, id, "receiver");
      ans = r >= 0 && comp_ntype(c, r) == TY_POLY;
    }
  seen_nt = c->nt; seen_count = c->nt->count;
  return ans;
}

int class_ivars_ordered(Compiler *c) {
  static const NodeTable *seen_nt;
  static int seen_count = -1, ans;
  if (seen_nt == c->nt && seen_count == c->nt->count) return ans;
  ans = 0;
  for (int id = an_calls_named_first(c, "instance_variables"); id >= 0 && !ans; id = an_calls_named_next(id)) {
    int r = nt_ref(c->nt, id, "receiver");
    ans = r >= 0 && (comp_ntype(c, r) == TY_POLY || comp_ntype(c, r) == TY_CLASS);
  }
  seen_nt = c->nt; seen_count = c->nt->count;
  return ans;
}

/* Is the write or assignment target `id` a statement of a class or module
   body that runs when the program loads, under no condition? */
static int cvar_write_in_body(Compiler *c, const int *par, int id) {
  const NodeTable *nt = c->nt;
  int in_class = 0;
  while (par[id] >= 0 && (nt_kind(nt, par[id]) == NK_MultiWriteNode || nt_kind(nt, par[id]) == NK_MultiTargetNode ||
                          nt_kind(nt, par[id]) == NK_SplatNode))
    id = par[id];
  for (int p = par[id]; p >= 0; p = par[p]) {
    NodeKind k = nt_kind(nt, p);
    if (k == NK_ProgramNode) return in_class;
    if (k == NK_ClassNode || k == NK_ModuleNode || k == NK_SingletonClassNode) in_class = 1;
    else if (k != NK_StatementsNode) return 0;
  }
  return 0;
}

/* Is each class variable `nm` of the program set by such a statement? A
   read of one that is takes no check. The names that are not are listed
   once, at the first question (all asked while emitting C). */
static int cvar_surely_set(Compiler *c, const char *nm) {
  if (!c->cvar_unset.built) {
    const NodeTable *nt = c->nt;
    const int *par = comp_parent_map(c);
    unsigned char **set = sp_xcalloc((size_t)c->nclasses + 1, sizeof *set);
    for (int i = 0; i < c->nclasses; i++) set[i] = sp_xcalloc((size_t)c->classes[i].ncvars + 1, 1);
    for (int pass = 0; pass < 2; pass++) {
      NodeKind wk = pass ? NK_ClassVariableTargetNode : NK_ClassVariableWriteNode;
      NT_FOREACH_KIND(nt, wk, id) {
        HolderRef h;
        if (!cvar_write_in_body(c, par, id) || !holder_of_node(c, id, &h) || h.cid < 0) continue;
        if (h.idx >= 0) set[h.cid][h.idx] = 1;
      }
    }
    int cap = 0;
    for (int i = 0; i < c->nclasses; i++) {
      for (int j = 0; j < c->classes[i].ncvars; j++) {
        const char *cv = c->classes[i].cvars[j];
        if (set[i][j] || comp_cvar_owner(c, i, cv) != i) continue;
        SP_VEC_ENSURE(c->cvar_unset.names, cap, c->cvar_unset.n + 1, 8);
        c->cvar_unset.names[c->cvar_unset.n++] = cv;
      }
      free(set[i]);
    }
    free(set);
    if (c->cvar_unset.n) qsort(c->cvar_unset.names, (size_t)c->cvar_unset.n, sizeof *c->cvar_unset.names, sp_str_ptr_cmp);
    c->cvar_unset.built = 1;
  }
  return !c->cvar_unset.n ||
         !bsearch(&nm, c->cvar_unset.names, (size_t)c->cvar_unset.n, sizeof *c->cvar_unset.names, sp_str_ptr_cmp);
}

/* May a read of `nm` find it unset: no class body surely assigns it, or a
   call may remove it? */
int cvar_may_be_missing(Compiler *c, const char *nm) {
  const NodeTable *nt = c->nt;
  if (!nm) return 0;
  if (!cvar_surely_set(c, nm)) return 1;
  for (int k = an_calls_named_first(c, "remove_class_variable"); k >= 0; k = an_calls_named_next(k)) {
    int an = 0; int aa = nt_ref(nt, k, "arguments");
    const int *av = aa >= 0 ? nt_arr(nt, aa, "arguments", &an) : NULL;
    if (an != 1) continue;
    NodeKind ak = nt_kind(nt, av[0]);
    const char *s = ak == NK_SymbolNode ? nt_str(nt, av[0], "value") : ak == NK_StringNode ? nt_str(nt, av[0], "content") : NULL;
    if (s && sp_streq(s, nm)) return 1;
  }
  return 0;
}
