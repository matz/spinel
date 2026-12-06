# Where the Class reopening and the Module reopening both give a method,
# Module (a Class) answers Class's, a module (Kernel too) Module's, and a
# builtin class Class's.
class Module
  def kind_tag = "module #{name}"
  def only_m = "m #{self}"
end
class Class
  def kind_tag = "class #{name}"
end
class A; end
module M; end
puts Module.kind_tag, Class.kind_tag, A.kind_tag, M.kind_tag, Kernel.kind_tag, String.kind_tag, Module.only_m, Class.only_m
