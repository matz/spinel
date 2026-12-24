# A Range or an Enumerator splatted into a class's new spreads its members
class A
  attr_reader :l
  def initialize(*l) = @l = l
end
class B < A
end
p A.new(*1..10).l
p B.new(*1..10).l
p A.new(*(1..3)).l
r = 1..4
p A.new(*r).l
p A.new(0, *1..3, 9).l
def m(*a) = a
p m(*1..5), m(*r), m(0, *1..2)
p [*1..3], A.new(*[1, 2]).l
class C
  def initialize(*l)
    @l = l
  end
  attr_reader :l
end
p C.new(*1..3).l, C.new(*"a".."c").l
def self.k(a, *b) = [a, b]
p k(*1..3)
p A.new(*1..3).l.size
class A
  def initialize(*l) = @l = l
  attr_reader :l
end
h = {a: 1}
p A.new(*nil).l, A.new(*h).l, A.new(*5).l
s = Struct.new(:a, :b)
p s.new(*1..2)
class T9
  def to_a = [7, 8]
end
p A.new(*T9.new).l
p A.new(*[1, 2].each).l
class E
  def initialize(a, b, *c) = @l = [a, b, c]
  attr_reader :l
end
p E.new(*1..4).l
class F
  def initialize(a, b = 5) = @l = [a, b]
  attr_reader :l
end
p F.new(*1..2).l
class G < A
  def initialize(*x) = super(*x)
end
p G.new(*1..2).l
class H < A
  def initialize(n) = super(*1..n)
end
p H.new(3).l
x = [A, G][0]
p x.new(*1..2).l
class A
  attr_reader :l
  def initialize(*l) = @l = l
  def self.mk(*a) = new(*a)
  def self.r(n) = new(*1..n)
  def self.s(n) = self.new(*(1..n))
end
r = 1..3
p A.r(3).l, A.s(2).l, A.mk(*r).l
k = A
p k.new(*r).l
P2 = Data.define(:a, :b)
p P2.new(*1..2)
S2 = Struct.new(:a, :b)
p S2.new(*1..2)
p Array.new(*2..2), Array.new(*[2, 0])
module Mo
  class In
    attr_reader :l
    def initialize(a, *l) = @l = [a, l]
  end
end
p Mo::In.new(*r).l
p Mo::In.new(*[4, 5].each).l
p Mo::In.new(*"x".."z").l
class NoI; end
begin; NoI.new(*1..2); rescue ArgumentError => e; p e.message; end
begin; P2.new(*1..3); rescue ArgumentError => e; p e.message; end
class TwoA
  def initialize(a, b) = @s = a + b
  attr_reader :s
end
p TwoA.new(*1..2).s
begin; TwoA.new(*1..3); rescue ArgumentError => e; p e.message; end
p Time.new(*2020..2020).year
p A.new(*1.0.step(2.0, 0.5)).l, A.new(*[3, 4].map).l
e = Class.new(StandardError) { def initialize(*a) = super(a.inspect) }
p e.new(*1..2).message

# ...and into a Method object's call
def m4(*a, k: 0) = [a, k]
def two(a, b) = [a, b]
r = 1..3
class A
  def im(*a) = a
  def self.cm(*a) = a
end
o = method(:m4)
p o.call(*r), o.(*r), o.call(0, *r), o.call(*r, k: 2)
p A.new.method(:im).call(*r), A.method(:cm).call(*r), A.new.method(:im).unbind.bind(A.new).call(*r)
p A.instance_method(:im).bind_call(A.new, *r)
p method(:two).call(*1..2)
begin; method(:two).call(*r); rescue ArgumentError => e; p e.message; end
f = method(:m4) >> ->(x) { x }
p f.call(*r)
pr = method(:m4).to_proc
p pr.call(*r), pr.(*[7, 8].each)
g = ->(a, *b) { [a, b] }
p (g << ->(*x) { x.sum }).call(*r)
b = [o, g]
p b[0].call(*r), b[1].call(*r)
x = [A.new, 1][0]
p x.im(*r), x.public_send(:im, *r), x&.im(*r)
p A.new.then { |z| z.im(*r) }
