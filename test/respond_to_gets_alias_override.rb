# An alias of respond_to? or gets: over a method the superclass has, and before one of the class's own
class A0
  def foo(x) = "A0#{x}"
end
class B0 < A0
  alias foo respond_to?
end
p B0.new.foo(:to_s), B0.new.foo(:nope), A0.new.foo(1)
[A0.new, B0.new].each { |o| p o.foo(:nope) }
class A1
  def foo(x) = "A1#{x}"
end
class B1 < A1
  alias_method :foo, :respond_to?
  def respond_to?(m, all = false) = "own #{foo(m)}"
end
p B1.new.foo(:to_s), B1.new.respond_to?(:nope)
class B2
  alias rt respond_to?
  def respond_to?(m, all = false) = m == :magic || rt(m, all)
end
p B2.new.respond_to?(:magic), B2.new.respond_to?(:rt), B2.new.respond_to?(:zz), B2.new.rt(:magic)
class B3
  alias old respond_to?
  def respond_to?(*a) = [old(*a)]
  def go = (p respond_to?(:go), respond_to?(:zork), respond_to?(:puts, true))
end
B3.new.go
class A4
  def foo(*a) = "A"
end
class B4 < A4
  alias foo gets
  public :foo
end
$stdin = File.open(__FILE__)
p A4.new.foo, B4.new.foo
[A4.new, B4.new].each { |o| p o.foo }
class B5
  alias rl gets
  def gets(*a) = "own " + rl(*a).to_s
  def go = gets
  def raw = rl
end
$stdin = File.open(__FILE__)
p B5.new.go, B5.new.raw
