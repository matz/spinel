# A superclass constant that a const_set gives another class after its one
# write: `class K < A` reads HookBase, whose own class_eval runs. Spinel
# cannot follow the const_set, so it refuses the String class_eval.
class HookBase
  def self.class_eval(s) = puts("own class_eval: #{s}")
end
class Plain; end
A = Plain
Object.send(:const_set, :A, HookBase)
class K < A
  class_eval "def x = 1"
end
p K.new.respond_to?(:x)
