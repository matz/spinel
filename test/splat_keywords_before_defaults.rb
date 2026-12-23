# One splat of a call with keywords is read after the positionals that
# follow it, unless a keyword is more than a plain read. A default that
# runs code changes neither the splat nor the ** the call was given.
def m(a, *r, k: a) = [a, r, k]
def y1 = 7
b = [1,2,3]; p m(*b, b.pop, k: 5)
b = [1,2,3]; p m(*b, b.pop, k: y1)
b = [1,2,3]; p m(*b, k: b.pop)
b = [1,2,3]; p m(*b, (b << 9; 4), k: [1, 2])
b = [1,2,3]; p m(*b, b.pop, *b, k: 5)
X = [1, 2]
def e(a, b = (X.pop; 7), c, k: 0) = [a, b, c, k]
p e(*X, k: 3)
X.replace([1, 2, 3]); p e(*X, X.pop, k: 3)
H = {j: 1, k: 2}
def g(j: 0, i: (H[:k] = 9; 1), k: 0, **o) = [j, i, k, o]
p g(**H)
def f(a, *r, k: (X << 9; 5)) = [a, r, k]
X.replace([1, 2]); p f(*X, **{})
class K
  def initialize(a, *r, k: a) = (@v = [a, r, k])
  attr_reader :v
end
b = [1, 2, 3]; p K.new(*b, b.pop, k: 5).v
h = {k: 4}
b = [1, 2, 3]; p m(*b, b.pop, **h)
def n(a, b = a + 1, k: b, **o) = [a, b, k, o]
o = {x: 1}
b = [1, 1]; p n(*b, b.pop, **o)
# An interpolated object's to_s changes the splat's source.
class T
  def initialize(b) = @b = b
  def to_s = (@b.clear; "ts")
end
def q(a = 0, *r, k: a) = [a, r, k]
b = [1, 2, 3]; t = T.new(b); p q(*b, k: "#{t}")
b = [1, 2, 3]; t = T.new(b); p q(*b, "#{t}", *b, k: 1)
# A match reference is a plain read.
"ab" =~ /(a)/
b = [1, 2]; p m(*b, b.pop, k: $1)
# A shared constructor arm copies operands its caller rooted.
class V
  def initialize(a = 0, *r, q: a, k: ($b.clear; $h.clear; 1), **o) = @v = [a, r, k, o]
  attr_reader :v
end
class W < V; def initialize(*, **) = super; end
2.times do
  p [V, W].map { |c| $b = [1, 2, 3]; $h = {z: 1}; c.new(*$b, **$h).v }
end
# `<<=` appends to the Array the splat reads; a Hash's default block can too.
class A
  def initialize = @b = [1, 2]
  def go = m(*@b, k: (@b <<= 3; 1))
end
p A.new.go
D = [1, 2]
hh = Hash.new { |h, k| D << 9; 5 }
p m(*D, k: hh[:q])
