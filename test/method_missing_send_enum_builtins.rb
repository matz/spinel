# A method_missing that sends the name it is given on to an Array, a Hash or
# a Range runs the Enumerable methods written in Ruby in the builtins, with
# the caller's block or without one.
def t = (yield) rescue [$!.class, $!.message]
class W
  def initialize(o) = @o = o
  def method_missing(m, *args, &block) = @o.__send__(m, *args, &block)
end
class V
  def initialize(o) = @o = o
  def method_missing(m, *args) = @o.__send__(m, *args)
end
w = W.new([4, 1, 3])
p t { w.each_with_index.to_a }, t { w.minmax }, t { w.group_by.to_a }, t { w.partition.to_a }
p t { w.min_by.to_a }, t { w.flat_map.to_a }, t { w.take_while.to_a }, t { w.tally }
p t { w.cycle.first(4) }, t { w.grep(1..3) }, t { w.each_with_object([]).to_a }, t { w.find.to_a }
p t { w.filter_map.to_a }, t { w.count }, t { w.inject(:+) }
p t { w.each_with_index.map { |x, i| x * i } }, t { w.partition { |x| x > 1 } }, t { w.min_by { |x| -x } }
p t { w.take_while { |x| x > 2 } }, t { w.each_with_object([]) { |x, m| m << x * 2 } }, t { w.find { |x| x < 4 } }
h = W.new({ a: 1, b: 2 })
p t { h.each_with_index.to_a }, t { h.min_by { |_, v| -v } }, t { h.partition { |_, v| v > 1 } }
r = W.new(1..4)
p t { r.each_with_index.to_a }, t { r.minmax }, t { r.tally }
v = V.new([4, 1, 3, 1])
p t { v.tally }, t { v.minmax }, t { v.grep(1..3) }

# The blockless forms return the method's own Enumerator, whose each with a
# block runs the method.
p w.partition, h.partition
p t { w.partition.each { |x| x > 1 } }, t { w.min_by.each { |x| -x } }, t { w.max_by.each { |x| -x } }
p t { w.minmax_by.each { |x| -x } }, t { w.group_by.each { |x| x.odd? } }, t { w.flat_map.each { |x| [x, x] } }
p t { w.filter_map.each { |x| x * 2 if x > 1 } }, t { w.find.each { |x| x < 4 } }
p t { h.partition.each { |k, v| v > 1 } }, t { h.group_by.each { |k, v| v.odd? } }, t { h.min_by.each { |k, v| -v } }
p t { h.filter_map.each { |k, v| k if v > 1 } }, t { h.flat_map.each { |k, v| [k] } }
u = V.new({ a: 1, b: 2 })
p u.partition, t { u.partition.each { |k, v| v > 1 } }, t { u.group_by.each { |k, v| v.odd? } }
p t { V.new([4, 1, 3]).min_by.each { |x| -x } }
