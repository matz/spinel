# An empty array that a method fills through its parameter, whose objects'
# attribute is read back into a new object of the same class.
class Vec
  attr_accessor :x
  def initialize(x) = @x = x
end

def fill(b, n)
  b[0] = Vec.new(1.5)
  b[1] = Vec.new(n)
end

def push_into(b, v)
  b << v
end

def step(n)
  b = Array.new
  fill(b, n)
  rx = n * b[0].x + b[1].x
  Vec.new(rx)
end

def step_literal(n)
  b = []
  fill(b, n)
  Vec.new(n * b[0].x - b[1].x)
end

p step(2.0).x
p step(step(0.5).x).x
p step_literal(3.0).x

ints = Array.new
push_into(ints, 1)
push_into(ints, 2)
p ints, ints.sum

# one that stays empty, and one that takes values of two kinds
def size_of(a) = a.size
none = Array.new
p size_of(none), none
both = Array.new
push_into(both, :a)
both[1] = nil
p both, both.map(&:class)

# the same local holding an array or nothing
def maybe(flag)
  a = Array.new
  a = nil unless flag
  a
end
p maybe(true), maybe(false)
