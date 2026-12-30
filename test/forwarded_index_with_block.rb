# Array#index with a block, reached by a name a forwarder hands on, in a program that also calls another method of
# Enumerable's: it was a NoMethodError that named find_index.
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, x = false) = true
end

def try = (p yield) rescue puts("#{$!.class}: #{$!.message}")

ints = Fwd.new([3, 4, 3])
pairs = Fwd.new([[3, 4], [5, 6]])
none = Fwd.new([])

p ints.group_by { |x| x.odd? }
p ints.index { |x| x > 3 }
p ints.index { |x| x > 9 }
p ints.index(4)
p ints.index(9)
p ints.index.class
p pairs.index { |x| x.sum > 7 }
p pairs.index { |a, b| b == 6 }
p none.index { |x| x }
p ints.find_index { |x| x > 3 }
p ints.rindex { |x| x == 3 }

seen = []
p ints.index { |x| seen << x; x == 4 }
p seen
p ints.index { |x| break :out if x == 4 }
try { ints.index { |x| raise ArgumentError, "at #{x}" } }

def hand(t, m, *a, &b) = t.public_send(m, *a, &b)
p hand(%w[a b c], :partition) { |s| s > "a" }
p hand(%w[a b c], :index) { |s| s == "c" }
p hand([1.5, 2.5], :index) { |f| f > 2 }
p hand([nil, 1], :index) { |v| v }
p hand([nil, 1], :index, 1)
