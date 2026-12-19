# spinel: gc-stress
# An Array built where it is passed -- an empty `[]`, `Array.new(n) { ... }`,
# `Array.new(n, v)` -- types as the object Array its elements make, like the
# same value bound to a local first: the parameter that takes it stays an
# Array of W rather than an Array of untyped values.
class W
  def initialize(n)
    @n = n
  end

  def n
    @n
  end
end

class V < W
end

class Other
  def n
    100
  end
end

module M
  #: (String name, Array[W] attrs) -> Integer
  def self.node(name, attrs)
    attrs.sum { |a| a.n } + name.length
  end

  def self.grow(attrs, k)
    attrs << W.new(k)
    attrs.size
  end

  def self.total(attrs)
    attrs.sum { |a| a.n }
  end

  def self.mixed(xs)
    xs.sum { |a| a.n }
  end
end

w = W.new(3)
puts M.node("a", [w])
puts M.node("b", Array.new(0) { W.new(1) })
puts M.node("c", Array.new(2) { |i| W.new(i + 10) })
puts M.node("d", [])

puts M.grow([W.new(1)], 2)
puts M.grow([], 5)
puts M.grow(Array.new(3) { W.new(0) }, 7)

puts M.total([])
puts M.total(Array.new(2) { W.new(4) })
puts M.total([W.new(8)])

# another class's or a subclass's elements leave the parameter boxed, and so
# does a fill, which the element evidence does not reach yet
puts M.mixed([Other.new])
puts M.mixed(Array.new(1) { W.new(6) })
puts M.mixed(Array.new(2) { V.new(4) })
puts M.mixed(Array.new(2, w))
puts M.mixed([])
