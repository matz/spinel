# A method body redefines, removes or undefines a method that a subclass's
# method of the name calls super into: each super reaches the version that is
# live when it runs, and defined?(super) says whether there is one.
def try = p((yield rescue $!.class))

class Base
  def m(a = 1, k: 2, &b) = [:base, a, k]
end

# define_method in a class method
class A1 < Base
  def m(a = 1, k: 2) = [:own, a, k]
  def self.change = define_method(:m) { |a = 1, **k| [:new, a, k] }
end
class B1 < A1
  def m(a = 1, k: 2) = [:sub, defined?(super), super]
end
x = B1.new
try { x.m }
try { x.m(7, k: 8) }
A1.change
try { x.m }
try { x.m(7, k: 8) }

# remove_method: the class above answers
class A2 < Base
  def m(a = 1, k: 2) = [:own, a, k]
  def self.change = remove_method(:m)
end
class B2 < A2
  def m(...) = [:sub, super(...)]
end
class C2 < B2
  def m(*a, **k) = [:sub2, super(*a, **k)]
end
x = C2.new
try { x.m }
try { x.m(7, k: 8) }
A2.change
try { x.m }
try { x.m(7, k: 8) }

# undef_method: nothing answers, until a later def
class A3 < Base
  def m(a = 1, k: 2) = [:own, a, k]
  def self.change = undef_method(:m)
end
class B3 < A3
  def m(a = 1, k: 2)
    return [:none, a] unless defined?(super)
    [:sub, super]
  end
end
class C3 < A3
  def m(...) = [:sub, super(...)]
end
x = B3.new
y = C3.new
try { x.m(7) }
try { y.m(7, k: 8) }
A3.change
try { x.m(7) }
try { y.m(7, k: 8) }
class A3
  def m(a = 1, k: 2) = [:again, a, k]
end
try { x.m(7) }
try { y.m(7, k: 8) }

# a reader and an alias
class A4
  def initialize = (@v = 4)
  def v = :own
  def other = :other
  def self.reader = attr_reader(:v)
  def self.aliased = alias_method(:v, :other)
end
class B4 < A4
  def v = [:sub, super]
end
x = B4.new
try { x.v }
A4.reader
try { x.v }
A4.aliased
try { x.v }
