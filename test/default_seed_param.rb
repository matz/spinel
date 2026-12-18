# spinel: gc-stress
# A parameter some call leaves out takes its default: an Array built there
# (`[W.new]`, `[]`, `Array.new(0) { W.new }`, a constant) is one more value
# of the parameter, like an argument, so a parameter every caller and its
# default hand an Array of W stays an Array of W, not an Array of untyped
# values.
class W
  def initialize(n)
    @n = n
  end

  def n
    @n
  end
end

class Other
  def n
    100
  end
end

NONE = [W.new(5)].freeze

module M
  #: (String name, ?Array[W] attrs) -> Integer
  def self.node(name, attrs = Array.new(0) { W.new(0) })
    attrs.sum { |a| a.n } + name.length
  end

  def self.lit(attrs = [W.new(1)])
    t = 0
    attrs.each { |a| t += a.n }
    t
  end

  def self.grow(k, attrs = [])
    attrs << W.new(k)
    attrs.sum { |a| a.n }
  end

  def self.const(attrs = NONE)
    attrs.sum { |a| a.n }
  end

  def self.rows(rs = [])
    rs.sum { |r| r[0] * r[1] }
  end

  def self.two(x = 1, attrs = Array.new(2) { |i| W.new(i + 7) })
    x + attrs.sum { |a| a.n }
  end

  def self.mixed(xs = [W.new(2)])
    xs.sum { |a| a.n }
  end

  # a Method object passes an Array no call edge sees: the default must not
  # narrow the parameter past it
  def self.via(attrs = [W.new(1)])
    attrs.sum { |a| a.n }
  end
end

# a `super` passes the parent's method an Array no call edge sees: the
# default must not narrow the parameter past it
class Base
  def via(xs = [W.new(2)])
    xs.sum { |a| a.n }
  end
end

class Derived < Base
  def via(xs = [Other.new])
    super
  end
end

class Holder
  def initialize
    @none = [W.new(6)]
  end

  def pick(attrs = @none)
    attrs.sum { |a| a.n }
  end
end

puts M.node("a", [W.new(3)])
puts M.node("bc")
puts M.lit([W.new(4)])
puts M.lit
puts M.grow(2, [W.new(1)])
puts M.grow(3)
puts M.grow(4)
puts M.const([W.new(8)])
puts M.const
puts M.rows([[2, 3], [4, 5]])
puts M.rows
puts M.two
puts M.two(2)
puts M.two(3, [W.new(9)])
puts M.mixed([Other.new])
puts M.mixed
h = Holder.new
puts h.pick([W.new(11)])
puts h.pick
3.times { |i| puts M.lit([W.new(i)]) + M.lit }
puts M.via
puts M.method(:via).call([W.new(12)])
puts Base.new.via
puts Derived.new.via
