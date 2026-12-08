# `x OP= v` on a boxed value that can be an object of a String subclass
# with its own operator calls that operator, as `x = x OP v` does: a local,
# an ivar, `-=` and `|=`, beside builtin values in the same kind of slot;
# and an Array element, a Hash value and an attribute.
class Node
  def +(other) = Frag.new([self, other])
end

class Frag < Node
  attr_reader :values
  def initialize(values) = @values = values
  def +(other) = Frag.new([*@values, other])
end

class Bound < Node; end

class Lit < String
  def +(other) = Frag.new([self, other])
  def -(other) = "minus"
  def |(other) = "or"
  def &(other) = Lit.new("#{self}&#{other}")
end

def lit(s, *b) = b.empty? ? Lit.new(s) : Bound.new

class Q
  def initialize = @q = lit("a")
  def add = (@q += lit("b"); @q.class)
end
p Q.new.add
w = lit("SELECT")
w += lit("FROM")
w += lit("GROUP")
p w.class
p w.values.map(&:class)
x = lit("a")
x -= lit("b")
p x
y = lit("a")
y |= lit("b")
p y
z = lit("a")
z += lit("b") while z.is_a?(String)
p z.class
s = ARGV.size > 5 ? 1 : "plain"
s += "!"
p s
n = ARGV.size > 5 ? "s" : 2
n += 3
p n

a = [lit("a")]
a[0] += "idx"
p a[0].class
a[1] = lit("c")
a[1] -= "m"
p a[1]
h = {k: lit("a")}
h[:k] |= "h"
p h[:k]
r = [[lit("a")], {k: 1}][0]
r[0] += "boxed"
p r[0].class
o = Struct.new(:v).new(lit("a"))
o.v += "attr"
p o.v.class
o.v = lit("b")
o.v &= "c"
p o.v
b = [ARGV.size > 5 ? 1 : "s"]
b[0] += "!"
p b[0]
