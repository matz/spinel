# A Proc the program stores redefines a class-body macro's helper in a
# class_eval block, and the class body calls it before the macro. CRuby's
# macro reads the new helper ([:title_b]); the walk's record holds the
# Proc's def only as a body's version, which it has not recorded yet.
# Refused.
module Macros
  def column(name) = define_method("#{name}_#{sfx}") { 1 }
  def sfx = "a"
end
V = proc { Macros.class_eval { def sfx = "b" } }
class Base
  extend Macros
  V.call
  column :title
end
p Base.instance_methods(false)
