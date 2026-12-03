# Struct#deconstruct_keys and Data#deconstruct_keys with keys that are not
# written out as Symbols: an Array in a local, nil in a local, Strings,
# indexes, and a parenthesized expression.
S = Struct.new(:x, :y, :z)
s = S.new(1, 2, 3)
p s.deconstruct_keys([:x])
k = [:x]
p s.deconstruct_keys(k)
k2 = [:z, :x]
p s.deconstruct_keys(k2)
n = nil
p s.deconstruct_keys(n)
p s.deconstruct_keys(nil)
p s.deconstruct_keys((n; [:y]))
p s.deconstruct_keys(["y", "x"])
p s.deconstruct_keys([0, -1])
ks = ["x"]
p s.deconstruct_keys(ks)
idx = [2, 1]
p s.deconstruct_keys(idx)
p s.deconstruct_keys([:x, :nope, :y])
p s.deconstruct_keys([:x, :y, :z, :w])
empty = []
p s.deconstruct_keys(empty)
begin
  s.deconstruct_keys(1)
rescue TypeError => e
  p e.message
end

def keys_of(st, keys) = st.deconstruct_keys(keys)
p keys_of(s, [:y, :z])
p keys_of(s, nil)

D = Data.define(:x, :y)
d = D.new(x: 1, y: 2)
p d.deconstruct_keys(k)
p d.deconstruct_keys(n)
p d.deconstruct_keys(["y"])
h = s.deconstruct_keys(k2)
p h[:z]
p h.size
