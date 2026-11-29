# `alias_method method, method`, the new name the old, is how a library
# silences CRuby's warning when it redefines a method: it gives no method a
# definition it did not have. A program with one in a reopening of Module
# used to read as one that may define const_set (or any name) for its class
# values, and the class bodies' const_set lowering stayed off: the const_set
# below then set nothing, and M::K was uninitialized.
class Module
  def silence_redefinition_of_method(method)
    if method_defined?(method) || private_method_defined?(method)
      alias_method method, method
    end
  end
end
module M
  class Base
    def hi = "base"
  end
  const_set("K", Class.new(Base))
  const_set("LIMIT", 3)
end
p M::K.superclass, M::K.new.hi, M::LIMIT

class Foo
  def a = 1
  silence_redefinition_of_method(:a)
  def a = 2
end
p Foo.new.a
