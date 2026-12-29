# class_eval with a String in a class whose superclass is written through a
# constant: the superclass's own class_eval answers the call, as it does
# when the superclass is written by name.
class HookBase
  def self.class_eval(s) = puts("own class_eval: #{s}")
end
A1 = HookBase
A2 = A1
class K < A2
  class_eval "def x = 1"
end
p K.new.respond_to?(:x)

class Plain; end
P1 = Plain
class L < P1
  class_eval "def y = 2"
end
p L.new.y
