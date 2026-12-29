# A bare min or max with a count and a block runs the program's own method
# where self has one, and Enumerable's elsewhere.
class Own
  def min(n) = [:min, n, yield(1, 2)]
  def low(n) = min(n) { |x, y| x + y }
end
module Tools
  extend self
  def max(n) = [:max, n, yield(1, 2)]
  def high(n) = max(n) { |x, y| x + y }
end
class Named < Array
  define_method(:minmax_of) { |n| n }
  def lo(n) = [:lo, n]
  alias min lo
  def low(n) = min(n) { |x, y| y <=> x }
end
class Plain < Array
  def high(n) = max(n) { |x, y| x <=> y }
end
def max(n) = [:top, n]
p Own.new.low(4), Tools.high(5), Named.new([1]).low(6)
p Plain.new([3, 1, 2]).high(2), max(1)
