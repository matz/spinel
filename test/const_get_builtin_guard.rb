# const_get builtin fallback checks the receiver for BasicObject ancestry
# and stops when a qualified path's first segment resolves in the receiver.

class BO < BasicObject; end
class Model; X = 1; end
K = ARGV.empty? ? BO : Object
DYN_BO = Class.new(BO)

module Finder
  def find(n)
    const_get(n)
  rescue NameError => e
    [e.class, e.name, e.receiver, e.message]
  end
end
BO.extend(Finder)
Model.extend(Finder)

def dyn_get(k, n)
  k.const_get(n)
rescue NameError => e
  [e.class, e.name, e.receiver, e.message]
end

def lit_get(k)
  k.const_get(:String)
rescue NameError => e
  [e.class, e.name, e.receiver, e.message]
end

def lit_bo_get(k)
  k.const_get(:BasicObject)
rescue NameError => e
  [e.class, e.name, e.receiver, e.message]
end

def lit_root_get(k)
  k.const_get("::String")
rescue NameError => e
  [e.class, e.name, e.receiver, e.message]
end

s_str = ARGV.empty? ? "String" : "X"
s_bo = ARGV.empty? ? "BasicObject" : "X"
s_arr = ARGV.empty? ? ("Ar" + "ray") : "X"

p [:dyn_bo_str, dyn_get(BO, s_str)]
p [:dyn_dynbo_str, dyn_get(DYN_BO, s_str)]
p [:dyn_basic_str, dyn_get(BasicObject, s_str)]
p [:dyn_obj_str, dyn_get(Object, s_str)]
p [:dyn_model_str, dyn_get(Model, s_str)]
p [:dyn_bo_bo, dyn_get(BO, s_bo)]
p [:dyn_basic_bo, dyn_get(BasicObject, s_bo)]
p [:dyn_bo_arr, dyn_get(BO, s_arr)]
p [:dyn_basic_arr, dyn_get(BasicObject, s_arr)]
p [:lit_bo_str, lit_get(BO)]
p [:lit_dynbo_str, lit_get(DYN_BO)]
p [:lit_basic_str, lit_get(BasicObject)]
p [:lit_obj_str, lit_get(Object)]
p [:lit_bo_bo, lit_bo_get(BO)]
p [:lit_basic_bo, lit_bo_get(BasicObject)]
p [:lit_bo_root, lit_root_get(BO)]
p [:direct_basic_dyn, (begin; BasicObject.const_get(s_str); rescue NameError => e; [e.class, e.name, e.receiver, e.message]; end)]
p [:direct_basic_lit, (begin; BasicObject.const_get(:String); rescue NameError => e; [e.class, e.name, e.receiver, e.message]; end)]
p [:direct_basic_bo_dyn, BasicObject.const_get(s_bo)]
p [:direct_bo_dyn, (begin; BO.const_get(s_str); rescue NameError => e; [e.class, e.name, e.receiver, e.message]; end)]
p [:direct_bo_bo_dyn, BO.const_get(s_bo)]
p [:const_k_lit, (begin; K.const_get(:String); rescue NameError => e; [e.class, e.name, e.receiver, e.message]; end)]
p [:const_k_dyn, (begin; K.const_get(s_str); rescue NameError => e; [e.class, e.name, e.receiver, e.message]; end)]
p [:ext_bo_str, BO.find(s_str)]
p [:ext_model_str, Model.find(s_str)]

log = []
def side_recv(log, k)
  log << :recv
  k
end
p [:side_recv, (begin; side_recv(log, BO).const_get(s_str); rescue NameError => e; [e.name, e.message]; end), log]

f_false = ARGV.empty? ? false : true
p [:no_inherit_lit, (begin; Model.const_get(:String, false); rescue NameError => e; [e.name, e.message]; end)]
p [:no_inherit_dyn, (begin; Model.const_get(s_str, false); rescue NameError => e; [e.name, e.message]; end)]
p [:no_inherit_dynflag, (begin; Model.const_get(s_str, f_false); rescue NameError => e; [e.name, e.message]; end)]

module Outer
  String = 123
  def self.check(n)
    [Model.const_get(n), Model.const_get(:String)]
  end
end
p [:outer_shadow, Outer.check(s_str)]

module M
  module Process; end
end
module M2
  module Enumerator; end
end
module P
  module Process; end
end
class Sub
  include P
end

def dyn_ps(k)
  k.const_get("Process::Status")
rescue NameError => e
  [e.class, e.name]
end

def dyn_ps_cls(k)
  k.const_get("Process::Status")
rescue NameError => e
  e.class
end

p [:m_ps, (begin; M.const_get("Process::Status"); rescue NameError => e; [e.class, e.name, e.message]; end)]
p [:m_root_ps, M.const_get("::Process::Status")]
p [:obj_ps, Object.const_get("Process::Status")]
p [:model_ps, Model.const_get("Process::Status")]
p [:sub_ps, (begin; Sub.const_get("Process::Status"); rescue NameError => e; [e.class, e.name]; end)]
p [:m2_el, (begin; M2.const_get("Enumerator::Lazy"); rescue NameError => e; [e.class, e.name, e.message]; end)]
p [:obj_el, Object.const_get("Enumerator::Lazy")]
p [:dyn_ps_m, dyn_ps(M)]
p [:dyn_ps_obj, dyn_ps(Object)]
p [:dyn_ps_model, dyn_ps(Model)]
p [:dyn_ps_bo, dyn_ps_cls(BO)]
p [:dyn_ps_basic, dyn_ps_cls(BasicObject)]
