# A Method a factory makes (`def m = method(:ok?)`) is called out of a local,
# an ivar, an Array, a Hash or a parameter with an argument of another type
# than the one a direct call gave the methods it may hold: the top-level
# `ok?` and each subclass's own, three levels down. Each held method's
# parameter takes the argument, as in CRuby, where it raised TypeError at the
# Method's gate (the Float into an Integer) or ran the top-level method for a
# subclass's receiver.
def ok?(x) = x == 1
def tag(v, by: 0) = [:top, v, by]
class A
  def m = method(:ok?)
  def kw = method(:tag)
end
class B < A
  def ok?(x) = x.to_f > 2
  def tag(v, by: 0) = [:b, v, by]
end
class C < B
  def ok?(x) = x.to_s.size > 1
end
class D < C
  def ok?(x) = x.nil? ? :none : x.to_s
end
class Holder
  def initialize(m) = @m = m
  def run(v) = @m.call(v)
end
def via(m, v) = m.call(v)
p ok?(1), B.new.ok?(5), C.new.ok?(10), D.new.ok?(3)
p tag(1, by: 2), B.new.tag(1, by: 2)
mm = D.new.m
p mm.call(3.5), mm.call("ab"), mm.call(nil)
h = Holder.new(C.new.m)
p h.run(2.5), h.run("xyz")
ms = [A.new.m, B.new.m, C.new.m, D.new.m]
vs = [3.5]
ms.each { |e| p e.call(vs[0]) }
p ms.map { |e| e.call("abc") }
p ms.map { |e| e.call(nil) }
hm = {c: C.new.m, d: D.new.m}
p hm[:c].call(4.25), hm[:d].call(nil)
p via(B.new.m, "7.5"), via(D.new.m, 1.5)
p [A.new.kw, B.new.kw].map { |k| k.call(1.5, by: "s") }
# The arm a direct call typed Integer, with a Float through a local.
def big?(x) = x == 1
class E
  def m = method(:big?)
end
class F < E
  def big?(x) = x > 2
end
p F.new.big?(5)
fm = F.new.m
p fm.call(3.5)
