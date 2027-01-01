# `o.method(:run)` in a method that also asks `respond_to?(:run)` binds the
# definition in force where it runs, not the one a later body makes.
class B
  def run(x) = [:one, x]
  def self.go(x) = [:go, x]
end
class K < B
end
def all(o)
  p o.respond_to?(:run)
  p o.method(:run).call(3) if o.respond_to?(:run)
  p o.method(:run).unbind.bind(o).call(4), o.method(:run).owner, o.method(:run).arity
end
def cls(k)
  p k.respond_to?(:go), k.method(:go).call(1)
end
def im = p(K.method_defined?(:run), K.instance_method(:run).owner)
all(K.new)
all(B.new)
cls(K)
im
class K
  def run(a, b = 2) = [:kid, a, b]
  def self.go(x) = [:kid_go, x]
end
all(K.new)
all(B.new)
cls(K)
im
class B
  def run(*) = :base2
end
all(K.new)
all(B.new)

module M
  def m1(x) = [:m1, x]
end
class C
  include M
end
def mod(o) = p(o.respond_to?(:m1), o.method(:m1).call(1), [o].map { |q| q.method(:m1).call(2) })
mod(C.new)
class C
  def m1(x) = [:c1, x]
end
mod(C.new)

# a name nothing defines yet
class D
end
def none(o)
  return p(:none) unless o.respond_to?(:late)
  p o.method(:late).call
end
none(D.new)
class D
  def late = :late
end
none(D.new)

# the owner is the one in force at the capture, kept after a later def
def grab(o) = o.method(:sum2)
class P
  def sum2 = :p
end
class Q < P
end
ms = [grab(Q.new), grab(P.new)]
class Q
  def sum2 = :q
end
ms << grab(Q.new)
p ms.map(&:owner)
def own2(o) = p(o.method(:sum2).owner)
own2(Q.new)
own2(P.new)
class P
  def sum2 = :p2
end
own2(Q.new)
own2(P.new)
