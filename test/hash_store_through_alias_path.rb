# A key or value of another kind stored through another name of a Hash: a local
# written a constant's path (`h = A::H`, `h = k::H`), or a method's answer when
# the call has arguments. The store reaches the Hash itself.
class A; H = { a: 1 }; J = { a: 1 }; K = { a: 1 }; end
class B; J = { z: 0 }; K = { z: 0 }; end
h = A::H
h["b"] = [2]
p A::H, h

k = [A, B].last
j = k::J
j["b"] = 2
p A::J, B::J

def tab(k) = k::K
tab(A)["b"] = 2
tab(B)[:c] = "s"
p A::K, B::K

class Deep; module In; T = { 1 => :a }; end; end
def put(v)
  t = Deep::In::T
  t["k"] = v
end
put(nil)
p Deep::In::T

# an Array by a path, as before
class C; R = [1]; end
class D; R = [2]; end
r = C::R
r << "s"
q = [C, D].last::R
q << :t
p C::R, D::R

# a method's answer
L = { a: 1 }
def one(n) = L
one(1)["b"] = 2
p L

def pick(a, b, f) = f ? a : b
def picks
  x = { a: 1 }
  y = { z: 0 }
  pick(x, y, true)["b"] = 2
  pick(x, y, false)["c"] = [1]
  p x, y
end
picks

class Own
  def initialize = @h = { a: 1 }
  def h(n) = @h
  def self.h(n) = (@h ||= { a: 1 })
end
o = Own.new
o.h(1)["b"] = 2
p o.h(2)
Own.h(1)["b"] = [2]
p Own.h(2)

def id(h, k: 1) = h
def kw
  x = { a: 1 }
  id(x, k: 2)["b"] = 2
  x
end
p kw
