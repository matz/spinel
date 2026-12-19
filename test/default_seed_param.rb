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

# Array.new builds its elements from the block only after an Integer size or
# none. A copy (`Array.new(xs) { ... }` drops the block) holds what xs holds,
# and a fill holds its one value: such a default keeps the parameter boxed.
class Copies
  def copy(xs = Array.new([Other.new]) { W.new(3) }) = xs.sum { |a| a.n }
  def same(xs = Array.new([W.new(5)]) { W.new(3) }) = xs.sum { |a| a.n }
  def plain(xs = Array.new([Other.new])) = xs.sum { |a| a.n }
  def fill(xs = Array.new(2, W.new(4))) = xs.sum { |a| a.n }
  # an if / ternary default's arms are not built at the narrowed kind
  def pick(f, xs = f ? [W.new(1)] : [W.new(2), W.new(4)]) = xs.sum { |a| a.n }
  # the same through a Mutex#synchronize block or parentheses
  def locked(xs = LOCK.synchronize { Array.new([Other.new]) { W.new(3) } }) = xs.sum { |a| a.n }
  def paren(f, xs = (g = f; g ? [W.new(1)] : [W.new(2)])) = xs.sum { |a| a.n }
  # a block form built inside the block is built at the parameter's kind
  def built(xs = LOCK.synchronize { Array.new(2) { W.new(4) } }) = xs.sum { |a| a.n }
  # an empty `[]` it answers adds no value, as a `[]` default does not
  def none(xs = LOCK.synchronize { [] })
    xs << W.new(7)
    xs.sum { |a| a.n }
  end
end
LOCK = Mutex.new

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
c = Copies.new
puts c.copy, c.copy([W.new(2)]), c.same, c.same([W.new(2)])
puts c.plain, c.plain([W.new(2)]), c.fill, c.fill([W.new(2)])
puts c.pick(true), c.pick(false), c.pick(true, [W.new(3)])
puts c.locked, c.locked([W.new(2)]), c.paren(true), c.paren(false), c.paren(true, [W.new(3)])
puts c.built, c.built([W.new(2)])
puts c.none([W.new(3)]), c.none
