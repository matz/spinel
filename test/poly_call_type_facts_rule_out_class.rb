# A call on a boxed receiver whose class facts rule out every class of the
# program that defines the name answers what the builtin answers: neither
# Gauge#values (an Integer) nor Meter#values (a String) is an arm of
# `v.values` on a value that is never a Gauge or a Meter, so the call is a
# Hash's values, an Array, and `.sort` after it is an Array's.
# Where the facts leave one class that defines the name (`u` may hold a
# Meter), the union of that class's answer and the builtin's still applies,
# and where the receiver may hold a Gauge, the dispatch still reaches it.
class Gauge
  def initialize(x) = @x = x
  def values = @x
end

class Meter
  def initialize(s) = @s = s
  def values = @s * 2
end

class Ranked
  def initialize(s) = @s = s
  def sort = @s + "!"
end

def pick(k)
  xs = [1, "s", {"b" => 2, "a" => 1, "c" => 0}]
  xs[k]
end

def sorted_values(v) = v.values.sort

v = pick(ARGV.size + 2)
counts = v.values.sort
p counts, counts.first + 1, counts.sum, counts.map { |n| n * 2 }
p sorted_values(pick(ARGV.size + 2)).last
p Ranked.new("r").sort

u = [Meter.new("m"), {"k" => 5}]
p u.map { |x| x.values }
p [u[ARGV.size].values.size, u[ARGV.size + 1].values.size]
p Gauge.new(0).values

w = [Gauge.new(7), {"z" => 9}][ARGV.size]
p w.values
p [Gauge.new(3), {"y" => 4}].map(&:values)
