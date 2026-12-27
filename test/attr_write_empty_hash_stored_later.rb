# `obj.map = {}` on a receiver of several classes, whose attributes hold Hashes of different kinds, a def for a
# writer and a Struct's member among them: a store of another key into its answer is the attribute's too.
class Ctx
  attr_accessor :map
end
class Other
  attr_accessor :map
end
class Logged
  attr_reader :map
  def map=(v)
    @map = v
  end
end
Pair = Struct.new(:map)
def reset_map(obj) = obj.map = {}
def reset_new(obj) = obj.map = Hash.new
h = {1 => 2.5}
c = Ctx.new
c.map = h
c.map[2] = 1.5
p h
o = Other.new
o.map = {"k" => "v"}
[[c, 1, 0.5], [o, "z", "w"], [Logged.new, :a, 1], [Pair.new({a: 1}), nil, 1]].each do |x, k, v|
  m = reset_map(x)
  m[k] = v
  m[:lit] = 1
  p m, x.map, m.equal?(x.map)
  n = reset_new(x)
  n["s"] = v
  p n, x.map
end

# with attributes alone
class Left
  attr_accessor :kept
end
class Right
  attr_accessor :kept
end
def reset_kept(obj)
  obj.kept = {}
end
l = Left.new
l.kept = {1 => 2.5}
r = Right.new
r.kept = {"k" => "v"}
[[l, 1, 0.5], [r, "z", "w"]].each do |x, k, v|
  m = reset_kept(x)
  m[k] = v
  p m, x.kept
  m = reset_kept(x)
  m[:q] = v
  p m, x.kept
end
