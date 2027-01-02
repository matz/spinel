# A `def o.m` over a class's method of other parameters leaves a top-level variable with the name of one of its
# parameters alone: that one may have methods of its own.
b = Object.new
def b.other = 1
class W
  def m(a, b = 7) = [:cls, a, b]
end
w = W.new
def w.m(a, b = 1) = [a, b]
p w.m(1), W.new.m(1), b.other
size = Object.new
class << size
  def other = 1
end
class X
  def m(a, size: 7) = [:cls, a, size]
end
x = X.new
def x.m(a, size: 1) = [a, size]
p x.m(1), X.new.m(1), size.other
r = Object.new
def r.q = 2
s = Object.new
def s.q = 3
class V
  def m(*r, **s) = [:cls, r, s]
end
v = V.new
def v.m(a = 0, *r, **s) = [a, r, s]
p v.m(1, 2, z: 2), V.new.m(1, z: 1), r.q, s.q
