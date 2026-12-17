# The copy sees all key expressions, even keys which cannot match.
h = {1 => "a"}
p h.except((h[1] = "b"; "1"))
p h.slice(1, (h[1] = "c"; 1))
p h

# A splat contributes individual keys with their original types.
words = {"a" => 1, "b" => 2}
keys = [:a]
p words.slice(*keys)
p words.except(*keys)
p words.slice("b", *keys, "a", "b")

with_default = Hash.new(7)
with_default[:x] = 1
p with_default.slice(:x).default, with_default.except(:x).default, with_default.default
