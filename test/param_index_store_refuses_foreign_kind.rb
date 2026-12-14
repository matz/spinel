# spinel: not-cruby -- a typed array reached through an unfollowed path refuses a foreign kind, where CRuby stores it
# `q[i] = v` through a parameter, or `r[i][k] = v` through a rest's element,
# where the compiler does not follow the Array back to where it is built (a
# block kept in an instance variable, a curried lambda): an Array[Integer]
# cannot take a String, and the store raises TypeError as `q << v` does. It
# used to go into a promoted copy and the caller's Array silently kept its
# old element. A value of the Array's own kind, and nil, are stored in place.
class Keep
  def initialize(&b); @b = b; end
  def go(x); @b.call(x, [0]); end
end

def try
  yield
rescue TypeError => e
  puts e.message
end

a = [1, 2]
try { Keep.new { |q, _w| q[0] = "x" }.go(a) }
p a
try { Keep.new { |*r| r[0][1] = "y" }.go(a) }
p a
Keep.new { |q, _w| q[0] = 7 }.go(a)
Keep.new { |*r| r[0][1] = nil }.go(a)
p a

f = [1.5, 2.5]
try { Keep.new { |q, _w| q[0] = 1 }.go(f) }
try { Keep.new { |q, _w| q[1] = :s }.go(f) }
Keep.new { |*r| r[0][1] = 4.5 }.go(f)
p f

d = [1, 2]
l = lambda { |*r| r[0][0] = "f" }
try { l.curry[d] }
p d

# followed paths keep CRuby's answer
def run
  t = [1, 2]
  yield t, [3]
  p t
end
run { |*r| r[0][0] = "x" }
def set(q) = q[1] = :s
g = [5, 6]
set(g)
p g
# a parameter the body assigns names the body's own Array
def own(q)
  q = q.dup
  q[0] = "z"
  q
end
h = [8, 9]
p own(h), h
