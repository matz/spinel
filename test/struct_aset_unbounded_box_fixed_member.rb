# A String stored by `[]=` through a box the analysis cannot bound (an ivar
# read by name, holding what the constructor was given): the store may be
# any Struct's, as far as the facts go, and the String is one its other name
# appends to, so it is stored as the handle. A Struct of the program with a
# member of another fixed type (a Pos, an Integer) and no String member does
# not refuse it: were the store that Struct's, it would meet the TypeError
# every value that does not fit a member meets where it runs, as a store of
# any other kind does. The Array and the Hash the box holds take the String.
Pos = Struct.new(:x, :y)
Info = Struct.new(:pos, :count)
class Holder
  def initialize(x) = @x = x
  def put(key, value) = instance_variable_get(:@x)[key] = value
  def get(key) = instance_variable_get(:@x)[key]
end
info = Info.new(Pos.new(3, 4), 1)
hh = Holder.new({})
hh.put("k", "v".dup)
h = Holder.new(["a", "b"])
s = "x".dup
h.put(0, s)
s << "y"
p info.pos.x, info.count, s, h.get(0), hh.get("k")
info.pos = Pos.new(5, 6)
info[:count] = 2
p info.to_a.map { |v| v.is_a?(Pos) ? v.x : v }
