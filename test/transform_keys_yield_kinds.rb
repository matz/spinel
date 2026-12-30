# transform_keys with a block handed on, whose sites answer keys of different kinds.
def keys_of(h, &b) = h.transform_keys(&b)
def keys_by(h) = h.transform_keys { |k| yield k }
def keys_same(h, &b) = h.transform_keys(&b)
h = { "a" => "1", "b" => "2" }
r = keys_of(h) { |k| k.to_sym }
p r, r[:a], r.key?("a")
r = keys_of(h) { |k| k.upcase }
p r, r["A"], r.keys
p keys_of(h) { |k| k.size }
p keys_by(h, &:to_sym)
p keys_by(h) { |k| k + "z" }
p keys_by(h) { |k| nil }
p keys_same(h) { |k| k.upcase }
p keys_same(h) { |k| k * 2 }
