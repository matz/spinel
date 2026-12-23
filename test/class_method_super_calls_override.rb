# A class method that super reaches runs with self the calling class, so the
# class methods it calls are that class's own where it has them.
class P1
  def self.foo(a)
    a << "A.foo"
  end
  def self.bar(a)
    a << "A.bar"
    foo(a)
  end
  def foo(a) = a << "A#foo"
end
class P2 < P1
  def self.foo(a)
    a << "B.foo"
    super(a)
  end
  def self.bar(a)
    a << "B.bar"
    super(a)
  end
end
p P1.bar([]), P2.foo([]), P2.bar([])
module M
  def tag = "M:" + label
  def label = "m"
end
class E1
  extend M
  def self.label = "e1"
  def self.tag = super + "."
end
p E1.tag
class A
  def self.run(l) = step(l << "A.run")
  def self.step(l) = l << "A.step"
  def self.fact(n) = n <= 1 ? 1 : n * fact(n - 1)
  def self.build(*a, **k, &b) = finish([a, k, b ? b.call : nil])
  def self.finish(x) = [:a, x]
  def self.deep = one
  def self.one = two
  def self.two = "a2"
end
class B < A
  def self.run(l) = super(l << "B.run")
  def self.build(*a, **k, &b) = super
end
class C < B
  def self.run(l) = super(l << "C.run")
  def self.step(l) = super(l << "C.step")
  def self.fact(n) = super(n) + 0
  def self.build(*a, **k, &b) = super
  def self.finish(x) = [:c, super]
  def self.deep = super
  def self.two = "c2" + super
end
class D < C; end
p A.run([]), B.run([]), C.run([]), D.run([])
p C.fact(4), D.fact(3)
p A.build(1, k: 2), B.build(1, k: 2) { 3 }, C.build(1, k: 2) { 4 }, D.build
p A.deep, B.deep, C.deep, D.deep
class << C
  def step(l) = l << "C.step2"
end
p C.run([]), D.run([])
class T
  def self.make(v) = new(convert(v))
  def self.convert(v) = v
  attr_reader :v
  def initialize(v) = @v = v
end
class U < T
  def self.make(v) = super
  def self.convert(v) = v.to_s + "!"
end
p T.make(1).v, U.make(1).v, U.make(2).class
[A, B, C].each { |k| p k.run([]) }
