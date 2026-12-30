# A program's own min, max or minmax yields as many values as it likes. On a
# receiver that may be one of several classes, `&pr` was wrapped in a block of
# two parameters, as Array's comparators take it, so a method that yields one
# value handed the lambda a nil for the second.
class Base
  def min = yield(10, 2)
  def max(n = 1) = yield(n, 7)
  def minmax = yield(1, 2, 3)
end
class Sub < Base
  def min = yield(10)
end
seen = lambda { |a, b = :none, *r| [a, b, r] }
both = [Base.new, Sub.new]
both.each { |o| p o.min(&seen), o.max(&seen), o.minmax(&seen) }
both.each { |o| p o.min(&lambda { |a, b = :none, *r| [a, b, r] }) }
# a comparator over them and over builtins
down = lambda { |a, b| b <=> a }
mixed = [Base.new, [3, 1, 2], ["b", "a"], {b: 1, a: 2}, (1..3), [1.5, 2, 1]]
mixed.each { |o| p o.min(&down) }
mixed.each { |o| p o.max(&down) }
mixed.each { |o| p o.max(2, &down) }
# an exception's own
class EncodingError
  def min = yield(10, 2)
end
class OwnError < EncodingError
  def min = yield(10)
end
begin
  raise OwnError
rescue => e
  p e.min(&seen)
end
