# k.new(x) on a Class value whose initialize types its parameter by a
# default constructs with an argument of another type, as CRuby's does

class A
  def initialize(a = 1) = @a = a
  def a = @a
end
class B
  def initialize(b = "x") = @b = b
  def a = @b
end
k = [A, B][ARGV.size]
p k.new("str").a
p k.new.a
k2 = A
p k2.new(2.5).a
def make(k, v) = k.new(v)
p make(A, "str").a
k3 = A
p k3.new([1]).a
p k3.new.a
klasses = { a: A }
p klasses[:a].new(:sym).a
