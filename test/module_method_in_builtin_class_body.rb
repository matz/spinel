# A bare call in the body of a class or module, a builtin one too, reaches a method of Module's.
class Module
  def hi(a) = p([self, a])
end
class Foo; hi 1; end
class Integer; hi 2; end
module Q; hi 3; end
String.hi 4
module Comparable; hi 5; end
class Module
  def undef_method(*a) = p([:mod, self, a])
end
class Foo
  def a = 1
  undef_method :a
end
p Foo.new.a
