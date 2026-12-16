# a class that writes its own tap / then: a call with a literal block is
# the class's method, not Kernel's

class Own
  def tap(&blk) = :own_tap
  def then = :own_then
end
class Base
  def number = 7
end
class Yields < Base
  def tap
    yield 42
    :yielded
  end
  def then = yield 10
  def yield_self = yield 20
end
p Own.new.tap { }
Own.new.tap { |x| p x }
p Own.new.then { |x| x }
p(Yields.new.tap { |v| p v })
Yields.new.tap { |v| p v + 1 }
p 5.tap { |x| p x }
p Yields.new.then { |v| v + 1 }
p Yields.new.yield_self { _1 + 2 }
p Base.new.then { |v| v.number }
