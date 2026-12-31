/* holder.h -- the variable a node names, and its C slot (#6765).

   A local, an instance variable, a global, a class variable and a
   constant each have their own way to find the slot behind a read or a
   write node: the scope's local, the ivar of the method's class (or the
   class body's, or the Toplevel's), the resolved global, the ancestor that
   owns the class variable, the constant table's entry. And each has its
   own C spelling for that slot: lv_<name> (or a cell), self->iv_<name> or
   civ_<Class>_<name>, gv_<name>, cvar_<Owner>_<name>, cst_<name>.

   holder_of_node answers both once: which holder a node names, as a
   HolderRef, and repr_of_holder its representation. holder_slot_buf
   spells its C slot. The emitters' arms do not all resolve an ivar or a
   class variable by the same rule yet (a class body's ivar, an
   instance_eval block, a multiple-assignment target); such an arm resolves
   the holder itself and builds the HolderRef with holder_ivar, or passes
   the class body it emits in to holder_of_node_in, and still spells the
   slot here. */
#ifndef SPINEL_HOLDER_H
#define SPINEL_HOLDER_H

#include "compiler.h"
#include "repr.h"

typedef enum {
  HK_NONE,
  HK_LOCAL,    /* a local or a parameter: lv */
  HK_IVAR,     /* cid, idx; cls_slot */
  HK_GVAR,     /* lv (the resolved global) */
  HK_CVAR,     /* cid (the owning ancestor), idx */
  HK_CONST     /* lv */
} HolderKind;

typedef struct {
  unsigned char kind;          /* HolderKind */
  unsigned char cls_slot;      /* HK_IVAR: the class-level C global
                                  (civ_<Class>_<name>), not the object's field */
  unsigned char runtime_owned; /* HK_GVAR: runtime-owned global ($_, $~, $0, $-w, $stdout, ...) */
  int node;                    /* the read, write or target node naming it */
  const char *name;        /* its Ruby name, as the node spells it */
  int cid, idx;            /* HK_IVAR / HK_CVAR: the class and its slot
                              index, -1 when the class has no entry */
  LocalVar *lv;            /* HK_LOCAL / HK_GVAR / HK_CONST: the slot */
  Repr r;                  /* repr_of_holder */
} HolderRef;

/* The holder kind a node of kind k names: a read, a write (=, ||=, &&=,
   op=) or a multiple-assignment target of a local, an ivar, a global, a
   class variable or a constant (bare or `A::B`, as a read, a write or a
   target). HK_NONE for any other node. */
HolderKind holder_kind_of(NodeKind k);
/* Is k a read or a write (not a target) of a global, a constant or a class
   variable: a node whose value repr_of answers as its slot's? */
int holder_static_node(NodeKind k);

/* The class a node in the class body `body` (-1 for none) sees as its
   own: the method's class, else that body's, else the Toplevel. -1 when
   there is none. */
int holder_scope_class(const Compiler *c, int node, int body);
/* The class body the analysis put `node` in (node_cbody), or -1. */
int holder_cbody(const Compiler *c, int node);
/* The class a class variable `node` in the class body `body` looks its
   name up from, CRuby's cref: holder_scope_class's, except in a class
   builder's block and the methods defined there, whose cref is the class
   around the builder (elab_cvar_cref_at). -1 when there is no class (the
   top level before the Toplevel class is made). */
int holder_cvar_class(const Compiler *c, int node, int body);
/* ...for a node in a method or in the class body the analysis put it in
   (node_cbody); -1 for one in main's top-level code outside both, whose
   class variables the Toplevel holds, which a caller registers apart */
int holder_cvar_class_in_body(const Compiler *c, int node);
/* The class that holds class variable `nm` for `node` in the class body
   `body`: holder_cvar_class's, or the ancestor that declares it
   (comp_cvar_owner). -1 when there is no class. */
int holder_cvar_owner(const Compiler *c, int node, const char *nm, int body);

/* Resolve `node` (holder_kind_of) to its holder, with the class body the
   analysis put it in. 1 with *out filled, or 0: not a holder node, no
   such local / global / constant, no class for an ivar or a class
   variable. *out is defined either way: cleared (kind HK_NONE) for a node
   that names no holder and for an ivar with no class; its kind, node and
   name set when a local, global, constant or class variable has no slot.
   An ivar or class variable the class has no entry for resolves
   with idx -1 (its slot is still spelled). An ivar resolves by
   holder_ivar_side: the object's field, or the class-level global
   (cls_slot) of a class method, a class body or main. */
int holder_of_node(const Compiler *c, int node, HolderRef *out);
/* Is h a class variable no write declares, with no class_variable_set left
   unplaced: a read through it raises NameError (emit_cvar_undeclared_raise)? */
int cvar_holder_unset(const Compiler *c, const HolderRef *h);
/* Does node `node` raise where it runs, before it does anything else: a
   read of such a class variable (cvar_holder_unset), or an op-write or
   `&&=` that starts with that read? */
int cvar_read_raises(const Compiler *c, int node);
int cvar_read_may_raise(const Compiler *c, int node);   /* ...or may, where it runs */
/* The object ivar node `node` names, by the one rule the analysis and the
   emitters share: an instance of *cid (IVS_INST) inside an
   instance_eval/exec splice (the receiver's class: the analysis's map for
   the node, else the splice being emitted) or in an instance method; the
   class *cid itself (IVS_CLASS) in a class method or a class or module
   body (with the blocks written there); main, the Toplevel pseudo-class's
   class side, anywhere else. 0, with *cid -1, when the node has no scope
   or there is no class to hold it. */
int holder_ivar_side(const Compiler *c, int node, int *cid);
int holder_ie_class_id(void);
/* The classes whose slot the ivar node `node` (a write, or a multiple
   assignment's target) stores into, with their side (*side, if asked): each class a
   boxed instance_eval/exec receiver can be (ie_poly_classes_at; *poly set
   for a boxed receiver), none where its classes are not known, else the one
   holder_ivar_side names. 0 when there is none. */
int ivar_node_classes(const Compiler *c, int node, int *out, int max, int *side, int *poly);
int const_path_on_class_value(const Compiler *c, int id, TyKind prt);   /* a path read off a Class value: no one slot */
int holder_of_node_slot(const Compiler *c, int node, HolderRef *out);   /* no Repr */
/* holder_of_node, in the class body `body` the caller says (codegen passes
   the body it is emitting, g_class_body_id); only a class variable's
   owner depends on it. */
int holder_of_node_in(const Compiler *c, int node, int body, HolderRef *out);
/* The ivar holder of `node` in class cid, by the caller's own storage
   rule: the class-level global when cls_slot, else the object's field. */
void holder_ivar(const Compiler *c, int node, int cid, int cls_slot, HolderRef *out);
/* The ivar holder named `name` (with leading `@`) in class cid, on `side`
   (IVS_INST, IVS_CLASS, or IVS_INST | IVS_CLASS for either; 0 matches
   nothing). Returns 1 when class cid has that slot (out->idx >= 0), 0
   otherwise. out may be NULL for an existence check; holder_ivar_slot
   leaves out->r zeroed for callers that only need the slot index. */
int holder_ivar_named(const Compiler *c, int cid, const char *name, int side, HolderRef *out);
int holder_ivar_slot(const Compiler *c, int cid, const char *name, int side, HolderRef *out);

/* Reflection on a class value. Only a declared class ivar fills out
   (optional) and carries an assignment flag. An independent singleton
   accessor stores a boxed value. */
typedef enum { CIV_NONE, CIV_ACCESSOR, CIV_DECLARED } ClassIvarSlot;
ClassIvarSlot holder_class_ivar(Compiler *c, int cid, const char *name, HolderRef *out);
/* Builtin class values use Class's reopening first, then Module's. */
int holder_builtin_class_ivar(Compiler *c, const char *name, HolderRef *out);
/* Module reopening sharing the same class-level storage, or -1. */
int holder_shared_module_ivar(Compiler *c, int cid, const char *name);
/* The ivar holder for bare attribute name `base` (without leading `@`) in
   class cid, on either side. out->name is set to the interned `@base` on hit. */
int holder_ivar_attr(const Compiler *c, int cid, const char *base, HolderRef *out);
/* The global holder for bare name `name` (without `$`, already resolved
   through comp_resolve_gvar if needed). Returns 1 when the global exists,
   0 otherwise. out may be NULL for an existence check. */
int holder_gvar(const Compiler *c, const char *name, HolderRef *out);
/* The class variable holder named `name` (with leading `@@`) in owning
   class cid. Returns 1 when class cid has that slot (out->idx >= 0), 0
   otherwise. out may be NULL for an existence check. */
int holder_cvar(const Compiler *c, int cid, const char *name, HolderRef *out);
/* The constant holder of `node` for resolved constant key `key`: for a
   caller that already ruled out a class-value switch on a ConstantPathNode.
   out may be NULL for an existence check; holder_const_slot leaves out->r
   zeroed for callers that only need out->lv. */
int holder_const(const Compiler *c, int node, const char *key, HolderRef *out);
int holder_const_slot(const Compiler *c, int node, const char *key, HolderRef *out);

/* The representation of h's slot: repr_of_slot for a local or a constant,
   repr_of_slot with gvar_is_oint -> RK_OPT for a global, repr_of_ivar /
   repr_of_cvar for an ivar or a class variable (an empty Repr, TY_UNKNOWN,
   when its class has no entry). */
Repr repr_of_holder(const Compiler *c, const HolderRef *h);

/* (holder_slot_buf, h's C slot as an lvalue appended to a Buf, and
   holder_static_handle_buf, the same for a read or write node of a global,
   a constant or a class variable that holds the shared handle, are declared
   with Buf in codegen_internal.h) */

/* Does the program list or remove main's ivars (`instance_variables`,
   `remove_instance_variable` on a receiver that can be main)? Each of main's
   class-level slots then carries the assigned flag counting assignments. */
int main_ivars_ordered(Compiler *c);
/* Does the program list the ivars of a class value (`k.instance_variables`)? The set flag of a class-level ivar then
   holds the count its first assignment took, as main's do. */
int class_ivars_ordered(Compiler *c);
/* The ivar slot of an attribute assignment `obj.x = v` (repr.c). */
int attr_assign_slot(Compiler *c, int id, HolderRef *out);
/* May a read of class variable `nm` find it unset: no class body surely
   assigns it, or a call may remove it? (holder.c) */
int cvar_may_be_missing(Compiler *c, const char *nm);

#endif
