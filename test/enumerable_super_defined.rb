# `defined?(super)` in a method Enumerable has behind it
class Walk
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def map(&b) = defined?(super)
  def select(&b)
    if defined?(super) then super else :none end
  end
  def sum = defined?(super) ? super : :none
  def other = defined?(super)
end
w = Walk.new
p w.map { |x| x }, w.select { |x| x > 1 }, w.sum, w.other

class Table < Hash
  def map(&b) = defined?(super)
end
p Table.new.map { |x| x }

Pair = Struct.new(:a, :b) do
  def map(&b) = defined?(super)
  def count = defined?(super) ? super : 0
  def other = defined?(super)
end
p Pair.new(1, 2).map { |x| x }, Pair.new(1, 2).count, Pair.new(1, 2).other
