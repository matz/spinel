# spinel: int64
# Routes by which a nil an Integer can hold reaches a Bignum member or parameter
def t; p yield; rescue NoMethodError => e; puts "NoMethodError"; rescue TypeError => e; puts "TypeError"; end
def g(x) = x
g(2**70)
n = [1].index(7)
t { g(*[n]).to_i }
a = [n]
t { g(*a).to_i }
def g2(x, y) = [x, y]
g2(2**70, 2**70)
t { g2(*[n, 2]).map { |e| e.respond_to?(:to_a) } }
t { g2(1, *[n]).map { |e| e.respond_to?(:to_a) } }
def g3(a, x, c) = x
g3(1, 2**70, 2)
t { g3(*[1], n, *[2]).to_i }
t { g3(1, *[n], 2).to_i }
module Mo; K = Struct.new(:v); D = Data.define(:v); module In; K = Struct.new(:v); end; end
Mo::K.new(2**70)
t { a1 = Mo::K.new(n); [a1.v.to_i, a1.v & 3, a1.v.respond_to?(:to_a), a1.v.eql?(nil)] }
Mo::D.new(2**70)
t { Mo::D.new(n).v.to_i }
t { Mo::D.new(v: n).v.to_i }
Mo::In::K.new(2**70)
t { Mo::In::K.new(n).v.to_i }
t { ::Mo::K[n].v.to_i }
def kw(x:) = x
kw(x: 2**70)
h = { x: n }
t { kw(**h).to_i }
def fw(...) = g(...)
t { fw(n).to_i }
class A; def f(x) = x; end
class B < A; def f(x) = super(x); end
class C < A; def f(x) = super; end
B.new.f(2**70)
C.new.f(2**70)
t { B.new.f(n).to_i }
t { C.new.f(n).to_i }
A.new.f(2**70)
t { A.new.send(:f, n).to_i }
t { A.new.public_send(:f, n).to_i }
t { A.new.__send__(:f, n).to_i }
def y = yield([1].index(7))
t { y { |z| g(z) }.to_i }
W = Struct.new(:v, keyword_init: true)
W.new(v: 2**70)
t { W.new(v: n).v.to_i }
t { W[v: n].v.to_i }
W2 = Struct.new(:v, :w)
W2.new(2**70, 2**70)
t { W2[n, 2].v.to_i }
x = W2.new(1, 2)
x.v = n
t { x.v.to_i }
x3 = W2.new(2**70, 2)
x3["v"] = n
t { x3.v.to_i }
x4 = W2.new(2**70, 2)
x4[0] = n
t { x4.v.to_i }
t { x4.dig(:v).to_i }
t { W2.new(*[n, 2]).v.to_i }
t { W2.new(**{ v: n, w: 1 }).v.to_i }
ks = Mo::K
t { ks.new(n).v.to_i }
t { [Mo::K][0].new(n).v.to_i }
pr = ->(q) { g(q) }
t { pr.(n).to_i }
t { [n].map { |e| g(e) }.map { |e| e.respond_to?(:to_a) } }
t { [n].each_with_object([]) { |e, acc| acc << g(e).to_i } }
E = Struct.new(:v) do
  def self.make(a) = new(a)
end
E.new(2**70)
t { E.make(n).v.to_i }

# a splat into boxed parameters carries the element's nil
def two(x, y) = [x, y]
two("a", "b")
m = [1].index(7)
p two(*[m, 2])
ms = [m]
p two(*ms, 1)
