# A method that forwards its block through __send__ with a runtime name,
# with an each site beside flat_map and filter_map sites whose blocks
# answer an Integer, nil, a String or nil, and an Array: each site's block
# answers its own value. The same through a forwarder that calls its block
# from a block of its own, with blocks whose value is a method's result, an
# instance variable's Array and an object.
class Box
  def initialize(v) = @v = v
  def v = @v
  def pick(k) = [1, "s", nil, :y][k]
  def inspect = "#<Box>"
end
def go(o, m, &b) = o.__send__(m, &b)
def via(o, m, &b) = o.__send__(m) { |v| b.call(v) }

a = [7, 8]
go(a, :each) { |x| x }
p(go(a, :flat_map) { |x| x })
p(go(a, :flat_map) { |x| nil if x > 9 })
p(go(a, :flat_map) { |x| x > 7 ? "s" : nil })
p(go(a, :flat_map) { |x| [x, nil] })
p(go(a, :flat_map) { |x| break x * 2 if x > 7; x })
p(go(a, :filter_map) { |x| x })
p(go(a, :filter_map) { |x| nil if x > 9 })
p(go(a, :filter_map) { |x| x > 7 ? "s" : nil })
p(go(a, :filter_map) { |x| [x, nil] })
p(go(a, :filter_map) { |x| break x * 2 if x > 7; x })
p(go(a, :filter_map) { |x| { x => 1 } })
p(go(a, :flat_map) { |x| nil })
bx = Box.new([1, "s"])
via(a, :each) { |x| x }
[go(a, :flat_map) { |x| bx.pick(x - 7) }, via(a, :flat_map) { |x| bx.pick(x - 7) }].each { |r| p r }
[go(a, :filter_map) { |x| bx.pick(x - 6) }, via(a, :filter_map) { |x| bx.pick(x - 6) }].each { |r| p r }
[go(a, :flat_map) { |x| bx.v }, via(a, :flat_map) { |x| bx.v }].each { |r| p r }
[go(a, :filter_map) { |x| bx }, via(a, :filter_map) { |x| bx }].each { |r| p r }
p(via(a, :flat_map) { |x| x })
p(via(a, :filter_map) { |x| nil if x > 7 })
p(via(a, :flat_map) { |x| nil })
[:each, :flat_map, :filter_map].each do |m|
  p(via(a, m) { |x| x })
  p(via(a, m) { |x| bx.pick(x - 7) })
  p(go(a, m) { |x| bx.v })
end
# An empty Array or Hash as the block's value, and a value given by next.
p(via(a, :filter_map) { |_| [] })
p(via(a, :filter_map) { |_| {} })
p(via(a, :filter_map) { |x| next [x] if x == 7; nil })
p(go(a, :filter_map) { |_| [] })
p(go(a, :filter_map) { |_| {} })
p(go(a, :filter_map) { |x| next [x] if x == 7; nil })
p(via(a, :flat_map) { |x| next [x] if x == 7; nil })
p(via(a, :filter_map) { |x| next "s" if x == 7; next if x == 9; nil })
