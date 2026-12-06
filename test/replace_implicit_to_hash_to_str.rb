# Hash#replace converts an object through #to_hash and String#replace
# through #to_str, as merge! and + do.
class W
  def initialize(h) = @h = h
  def to_hash = @h
end
class S
  def initialize(s) = @s = s
  def to_str = @s
end
class HH < Hash; end

h = {}
h.replace(W.new({b: 12}))
p h

g = {a: 1}
r = g.replace(W.new({"k" => 2}))
p g, r.equal?(g)

k = HH.new
k.replace(W.new({c: 3}))
p k

s = +"x"
s.replace(S.new("conv"))
p s

t = +"y"
u = t.replace(S.new("via expr"))
p t, u.equal?(t)

