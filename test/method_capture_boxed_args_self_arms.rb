# A Method a superclass's method captures runs a subclass's own method on
# a subclass's object. A call of it the receiver does not name (read out
# of an Array or a Hash, or handed on through a parameter) passes its
# boxed arguments to that method too, so a parameter a direct call typed
# takes the boxed value instead of refusing it.

def ok?(x) = x == 1

class A
  def m = method(:ok?)
end

class C < A
  def ok?(x) = x > 2
end

p C.new.ok?(5)
vs = [3.5, 1, "s", nil, 4]
ms = [C.new.m, A.new.m]
ms.each { |mm| p mm.call(vs[0]) }
def run(m, v) = m.call(v)
p run(C.new.m, vs[0])

class Box
  def initialize(m) = @m = m
  def go(v) = @m.call(v)
end
p Box.new(C.new.m).go(vs[0])

def scale(x, by: 1) = x * by

class P
  def m = method(:scale)
end

class Q < P
  def scale(x, by: 2) = x + by
end

class R < Q
  def scale(x, by: 3) = [x, by]
end

p Q.new.scale(5)
p R.new.scale(5, by: 1)
ns = [P.new.m, Q.new.m, R.new.m]
ns.each { |mm| p mm.call(vs[0]) }
ns.each { |mm| p mm.call(vs[4], by: vs[4]) }
p ns[2].call(vs[2]), ns[2].call(vs[3])
h = {f: Q.new.m}
p h[:f].call(vs[0], by: vs[0])
def via(m, v) = m.(v)
p via(ns[1], vs[0]), via(ns[0], vs[4])
p ns.map { |mm| mm.call(vs[4]) }
