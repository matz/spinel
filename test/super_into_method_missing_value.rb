# A super into a method whose own super reaches no method: the receiver's
# method_missing answers there, and its value is the super's.
class P
  def g = super
end
class C < P
  def g = ["c", super]
end
class D < C
  def method_missing(name, *args) = "mm:#{name}"
  def respond_to_missing?(name, priv = false) = true
end
p D.new.g

class A1
  def self.go(x) = super
  def i(x) = super
end
class B1 < A1
  def self.go(x) = [:b, super]
  def i(x) = [:bi, super]
  def self.method_missing(n, *a) = [:mm, n, a]
  def method_missing(n, *a) = [:imm, n, a]
end
class C1 < B1
  def self.go(x) = [:c, super(x + 1)]
  def i(x) = [:ci, super(x + 1)]
end
p B1.go(1), C1.go(1), B1.new.i(1), C1.new.i(1)
v = C1.go(3)
p v.size

# each class's own method_missing, where one below overrides it
class A2
  def self.method_missing(n, *a) = a.sum
  def self.go(x) = super
end
class B2 < A2
  def self.go(x) = super + 1
end
class C2 < B2
  def self.method_missing(n, *a) = a.sum * 10
end
p A2.go(1), B2.go(2), C2.go(3)
class I
  def method_missing(n, *a) = a.sum
  def go(x) = super
end
class J < I
  def method_missing(n, *a) = a.sum * 10
end
class Q2 < J
  undef_method :method_missing
end
p I.new.go(1), J.new.go(2)
[A2, C2, B2].each { |k| p k.go(4) }
