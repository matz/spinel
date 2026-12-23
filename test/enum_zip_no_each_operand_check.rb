# zip on an Enumerable with no each: every operand runs, one with no each is
# a TypeError, and then the NoMethodError names each, whatever the operands
class Bag
  include Enumerable
end
class Walk
  def each = puts("walk each")
end
def show
  yield
rescue NoMethodError, TypeError => e
  p [e.class, e.message, e.is_a?(NoMethodError) ? e.name : nil]
end
x = [7]
x = nil if ARGV.size > 99
n = 5
n = "s" if ARGV.size > 99
show { Bag.new.zip([1], x) }
show { Bag.new.zip([1], [2], [3], [4], [5], [6], x, [8], [9]) }
show { Bag.new.zip(1..2, { a: 1 }, Walk.new) }
show { Bag.new.zip([1], nil) }
show { Bag.new.zip(n, (puts "second operand"; [1])) }
show { Bag.new.zip(x) { |a| p a } }
r = [Bag.new, [1, 2]][ARGV.size]
show { p r.zip([3, 4], x) }
r = [[1, 2], Bag.new][ARGV.size]
show { p r.zip([3, 4], x) }
