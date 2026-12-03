# A class or module read out of a value of more than one type answers
# respond_to? for Class's and Module's own methods (new, name, superclass,
# instance_methods), but what its class undefines (Integer.new) or makes
# private (private_class_method :new), and a module has no new.
class Foo
  def self.bar = 1
end
class Single
  private_class_method :new
end
module Mod; end
f = [Foo, 1][0]
p f.respond_to?(:new), f.respond_to?(:name), f.respond_to?(:bar), f.respond_to?(:zork), f.respond_to?(:superclass)
s = [Single, 1][0]
p s.respond_to?(:new), s.respond_to?(:name)
m = [Mod, 1][0]
p m.respond_to?(:new), m.respond_to?(:name), m.respond_to?(:module_function)
p [String, 1][0].respond_to?(:new), [String, 1][0].respond_to?(:name)
p [Integer, 1][0].respond_to?(:new), [Integer, 1][0].respond_to?(:sqrt)
p [Kernel, 1][0].respond_to?(:new), [Kernel, 1][0].respond_to?(:name)
p [Comparable, 1][0].respond_to?(:instance_methods)
p [Rational, 1][0].respond_to?(:allocate), [Array, 1][0].respond_to?(:allocate)
p defined?([String, 1][0].new), defined?([Integer, 1][0].new)
class Integer
  def self.twice(x) = x * 2
end
class Gadget; end
def makes?(klass) = klass.respond_to?(:new)
p makes?(Integer), makes?(Gadget), makes?(Symbol), makes?(Float), makes?(NilClass)
p [Integer, 1][0].respond_to?(:twice), [Integer, 1][0].respond_to?(:new), [Integer, 1][0].respond_to?(:allocate)
