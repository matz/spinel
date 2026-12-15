# A splat beside `**` operands that come empty, as a delegator's
# method_missing forwards them, passes the splat's elements alone: an
# index assignment stays the two-argument one on a Hash and an Array.
require "delegate"

s = SimpleDelegator.new({ a: 1, b: 2 })
p s[:a]
s[:c] = 4
p s.values, s.keys
s.store(:d, 5)
p s.fetch(:d)

a = SimpleDelegator.new([1, 2, 3])
a[0] = 9
p a.to_a
a.push(4)
p a.size

class Fwd
  def initialize(t) = (@t = t)
  def method_missing(m, *args, **kw, &block) = @t.__send__(m, *args, **kw, &block)
  def respond_to_missing?(m, priv = false) = @t.respond_to?(m, priv)
end
f = Fwd.new({ x: 1 })
f[:y] = 2
p f.keys

h = { a: 1 }
args = [:z, 5]
kw = {}
h.__send__(:[]=, *args, **kw)
h.__send__(:[]=, *args, **{})
p h
x = [{ a: 1 }, [1, 2, 3]][1]
two = [0, 7]
x.__send__(:[]=, *two, **kw)
p x
y = [[1, 2, 3], { a: 1 }][0]
y.__send__(:[]=, *two, **kw)
p y
nonempty = { k: 1 }
z = [1, 2, 3]
one = [1]
z.__send__(:[]=, *one, **nonempty)
p z
