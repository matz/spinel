# An argument of a yield that runs the same block: the parameters of the outer
# run keep their own values.
class Kx
  def nest = yield([7], yield([], 1, 2).size)
  def go(x) = yield(10, x)
end
class Ky < Kx
  def go(x) = yield(1, super(x + 1))
end

def two = yield(1, yield(10, 20))
def other = yield(10, 20)

p Kx.new.nest { |a, b = 0, *c| a + [b, c.size] }
p two { |a, b| a * 100 + b }
p two { _1 * 100 + _2 }
p two { |a, b; t| t = a; t * 100 + b }
p two { |a, b| u = a; v = b; u * 100 + v }
p two(&:+)
p Ky.new.go(4) { |a, b| a * 100 + b }

def once = yield(yield(5) + 1)
p once { it * 2 }

def three = yield(1, yield(10, yield(3, 4)))
p three { |a, b| a * 100 + b }

def text = yield("x#{yield("y", 1)}", "z#{yield("k", 2)}")
p text { |a, b| "#{a}#{b}" }

def hash = yield({ k: 3 }, { k: yield({ k: 1 }, { k: 2 }) })
p hash { |a, b| a[:k] * 10 + b[:k] }

def keys(x) = yield(x, k: yield(x + 1, k: 7))
p keys(1) { |a, k:| a * 100 + k }

def destructured = yield([1, 2], yield([10, 20], 5))
p destructured { |(a, b), c| a * 100 + b * 10 + c }

def passed(&b) = yield(1, other(&b))
p passed { |a, b| a * 100 + b }

def called(&b) = b.call(1, b.(10, 20))
p called { |a, b| a * 100 + b }

def through = two { |a, b| yield(a, b) + 1 }
p through { |a, b| a * 100 + b }

def listed = [3, 4].each { |v| yield(v, yield(v + 1, 9)) }
listed { |a, b| p [a, b]; a + b }

def closures = yield(1, yield(10, 20))
kept = []
closures { |a, b| kept << -> { [a, b] }; a }
p kept.map(&:call)

# the operands still run in order
def ordered(x)
  @v = 1
  yield(yield(5, yield(@v += 1)), [@v], yield(x += 1, x), x)
end
p ordered(1) { |*c| c }

# a safe call reads its arguments only where there is a block
def maybe(&b) = b&.call(1, b.call(2, 3))
p maybe, maybe { |x, y| [x, y] }
def maybe_put(&b) = b&.call(puts("read"), b&.call(2, 3))
p maybe_put
p maybe_put { |x, y| [x, y] }

# defined? reads the yield and runs nothing
def asked = defined?(yield(1, yield(2, 3)))
p asked, asked { p :run }

# A call answers the value of its own block where the method comes from a module
module Pairs
  def nested = yield(1, yield(2, 3))
  def listed = yield(1, [yield(2, 3)])

  def guarded
    yield(1, yield(2, 3))
  ensure
    @done = true
  end

  def asked = block_given? ? yield(1, yield(2, 3)) : 5
end
class Left
  include Pairs
end
class Right
  include Pairs
end
p Left.new.nested { |x, y| [x, 0] }
p Left.new.nested { |x, y| x.to_s }
p Left.new.listed { |x, y| x }
p Right.new.listed { |x, y| [x, y] }
p Left.new.listed { |x, y| [x, y] }
p Right.new.guarded { |x, y| [x, 0] }
p Left.new.guarded { |x, y| x.to_s }
p Right.new.asked { |x, y| [x, 0] }
p Left.new.asked { |x, y| x.to_s }

# The yield as the receiver of `then` and `tap`, whose blocks take each call's own value
def wrapped = yield(1, [yield(2, 3)]).then { |z| [z] }
p wrapped { |x, y| 2.5 }
p wrapped { |x, y| x.to_s }
def tapped = [yield(1, yield(2, 3)).tap { |z| z }]
p tapped { |x, y| [x] }
p tapped { |x, y| x.to_s }

# A module's method that ends in an arm with the yield, whose copies take each call's own value
module Arms
  def both(f)
    f && yield("s", yield(4, "t"))
  end

  def either(f)
    !f || yield("s", 4)
  end
end
class Front; prepend Arms; end
class Back; include Arms; end
p Front.new.both(true) { |x, y| x == 1 }
p Back.new.both(true) { |x, y| nil }
p Front.new.both(true) { |x, *r| r }
p Front.new.both(false) { |x, y| y }
p Back.new.either(true) { |x, y| x == 1 }
p Back.new.either(true) { |x, *r| r }
