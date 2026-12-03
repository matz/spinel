# `obj.attr = []` (or `{}`, Array.new, Hash.new) on a receiver that can be
# instances of several classes, whose attributes hold different kinds of
# container: each class's store builds the empty container at its own
# attribute's kind, and the write answers the container that was stored.

class Ctx
  attr_accessor :items, :map
end

class Other
  attr_accessor :items, :map
end

Pair = Struct.new(:items, :map)

class Logged
  attr_reader :items, :map
  def items=(v)
    @items = v
  end
  def map=(v)
    @map = v
  end
end

def reset(obj)
  obj.items = []
end

def reset_map(obj)
  obj.map = {}
end

def reset_new(obj)
  obj.items = Array.new
end

c = Ctx.new
c.items = [1]
c.map = {1 => 2.5}
o = Other.new
o.items = ["s"]
o.map = {"k" => "v"}
s = Pair.new([1.5], {a: 1})
l = Logged.new

[[c, 7, 1, 0.5], [o, "t", "z", "w"], [s, 2.5, :z, 1], [l, 7, :z, 1]].each do |x, e, k, v|
  p reset(x)
  r = reset(x)
  r << e
  p r, x.items, r.equal?(x.items)
  m = reset_map(x)
  m[k] = v
  p m, x.map
  n = reset_new(x)
  p n.size, n.equal?(x.items)
end

p((c.items = []).size)
