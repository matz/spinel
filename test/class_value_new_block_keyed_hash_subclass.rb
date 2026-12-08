# `new` with a block on a Class value read from an Array, for Hash
# subclasses whose own instances have Symbol keys and String keys.

class SymSub < Hash; end
class StrSub < Hash; end

s0 = SymSub.new
s0[:a] = "x"
t0 = StrSub.new
t0["a"] = "x"
p s0, t0

pair = [SymSub, StrSub]
s1 = pair[0].new { |h, key| h[key] = key.to_s * 2 }
p s1[:cd], s1.class, s1
t1 = pair[1].new { |h, key| h[key] = key * 2 }
p t1["ef"], t1.class, t1
